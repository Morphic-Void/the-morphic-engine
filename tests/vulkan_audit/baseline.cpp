
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    baseline.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    07 Dec 26
//
//  CPU baseline validation and comparison against controlled Vulkan observations.

#include "tests/vulkan_audit/controlled.hpp"
#include "tests/vulkan_audit/baseline_platform.hpp"
#include "rendering/runtime/vulkan/baseline/vulkan_baseline_compare.hpp"
#include "schema/schema.hpp"
#include "schema/blocks/data_block_format.hpp"
#include "schema/types/type_compatibility.hpp"
#include "data_model/document_parser.hpp"
#include "data_model/document_translation.hpp"
#include "data_model/document_copy.hpp"
#include "data_model/baked_document_format.hpp"
#include "tests/support/test_allocator.hpp"
#include "tests/support/test_scopes.hpp"
#include "tests/environment/test_paths.hpp"
#include "foundation/platform/filesystem/file.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <climits>
#include <cstring>
#include <initializer_list>
#include <limits>

namespace audit_tests
{
using namespace rendering::vulkan;
SAccess controlled_access() noexcept;
SAccess controlled_addresses(const unsigned mask, const std::uint32_t count) noexcept;
SAccess controlled_inventory(const std::uint32_t count) noexcept;

static bool compose_baseline(SAuditFacts& facts, const SAuditProvenance& provenance, CBakedDocumentBlock& output,
    const platform::runtime::SReportCandidate* const platform = nullptr, const bool stale = false) noexcept
{
    CLiveDocument authored;
    schema::CBakedDataBlock snapshot;
    schema::CDataBlockView platform_view;
    schema::SDataBlockDiagnostic storage;
    schema::SDataOperationDiagnostic operation;
    SAuditProvenance historical = provenance;
    if (platform)
    {
        CBakedDocumentBlock source, copy;
        schema::CBakedDataBlock block;
        schema::CDataBlockView view;
        CLiveDocument declarations;
        schema::CResolvedTypes canonical;
        schema::SDiagnostic resolution;
        schema::SSchemaProcessingDiagnostic composition;
        if (!tests::compose_report(*platform, source, platform::reports::schema_source(), &composition) ||
            !block.adopt_local(std::move(source), storage) || !view.bind(block, {}, operation) ||
            !document_parser::parse(platform::reports::schema_source(), declarations).accepted() ||
            !canonical.resolve(declarations, resolution))
        {
            std::printf("Baseline native fixture construction stage %u reason %u operation %u\n", static_cast<unsigned>(composition.stage),
                static_cast<unsigned>(composition.reason), static_cast<unsigned>(operation.reason));
            return false;
        }
        historical.platform_status = EQueryStatus::success;
        historical.platform = { { platform->header.platform_instance }, platform->header.capture_id };
        historical.revision = 41u;
        historical.provider_status = { platform->header.capture_id, {}, platform::reports::ELastUpdate::succeeded, stale };
        platform::reports::CReportValidation validation;
        platform::reports::SFailure failure = validation.begin(view, historical.platform, canonical);
        bool finished{};
        unsigned steps{};
        while (!finished && (failure.reason == platform::reports::EReason::none))
        {
            ++steps;
            failure = validation.advance(finished);
        }
        if (failure.reason != platform::reports::EReason::none)
        {
            std::printf("Baseline native fixture validation steps %u stage %u reason %u\n", steps,
                static_cast<unsigned>(failure.stage), static_cast<unsigned>(failure.reason));
            return false;
        }
        validation.clear();
        if (!associate_platform(facts, view, historical) || !copy_audit_block(view.file_bytes(), copy, operation))
        {
            return false;
        }
        view.clear();
        block.clear();
        if (!snapshot.adopt_local(std::move(copy), storage) || !platform_view.bind(snapshot, {}, operation))
        {
            return false;
        }
    }
    if (!author_audit(facts, historical, authored))
    {
        return false;
    }
    const schema::SSchemaAssemblyPlan plan{ schema::ESchemaAssembly::existing, schema::ESchemaOutput::runtime_data_block, 1u };
    const schema::SSchemaProcessSource inputs[3]{ { &authored } };
    schema::SSchemaProcessingDiagnostic diagnostic;
    CBakedDocumentBlock bytes;
    if (!schema::process_schema(plan, inputs, {}, (platform ? bytes : output), diagnostic))
    {
        return false;
    }
    if (!platform) return true;
    schema::CBakedDataBlock fragment, combined;
    schema::CDataBlockView view;
    const schema::CDataBlockView* const sources[]{ &view, &platform_view };
    if (!fragment.adopt_local(std::move(bytes), storage) || !view.bind(fragment, {}, operation) ||
        !schema::repack_data(sources, 2u, {}, combined, operation))
    {
        return false;
    }
    output = {};
    return combined.release_local(output);
}

static void compare(tests::TTestContext& test, const CBaselineReport& previous, const CBaselineReport& fresh,
    SBaselineComparison& result, const schema::SDataOperationLimits limits = {}, const unsigned cancel_at = UINT_MAX);

// Build two outputs with no persistent identity. The active path and the
// monitor use report-local links, and the outputs share one compact mode.
static bool randr_platform(platform::runtime::SReportCandidate& candidate, const unsigned scenario) noexcept
{
    using namespace platform_report_v1;
    using Q = PlatformQueryKind;
    using S = PlatformSubjectKind;
    using I = PlatformNativeIdentityKind;
    constexpr schema::SSpanReference absent{ -1, 0, 0u };
    PlatformReportHeader& h = candidate.header;
    h.kind = PlatformReportKind::platform_report;
    h.schema_version = platform::reports::k_report_version;
    h.platform = PlatformBackend::linux_x11;
    h.query_profile = PlatformQueryProfile::linux_x11_randr_v1;
    h.clock = PlatformClock::system_awake_ns;
    h.visibility_scope = PlatformVisibilityScope::calling_session;
    h.capture_id = scenario + 9u;
    h.platform_instance = 7u;
    h.discovery = PlatformDiscovery::captured;
    h.coverage = PlatformCoverage::complete;
    h.capture_attempts = 1u;
    h.native_limits = platform::reports::k_native_limits;
    h.schema_limits = platform::reports::schema_limits({});
    const auto query = [&](std::uint32_t& id, const Q kind, const S subject = S::report,
        const std::uint32_t owner = 0u, const std::uint32_t count = 0u) noexcept
    {
        PlatformQueryResult row{};
        id = row.id = ++h.queries.count;
        row.kind = kind;
        row.api = PlatformQueryApi::x11_randr;
        row.subject_kind = subject;
        row.subject_id = owner;
        row.attempts = row.call_count = 1u;
        row.status = PlatformQueryStatus::success;
        row.diagnostic = { -1 };
        row.returned_count = count;
        ++h.native_calls;
        return candidate.queries.push_back(row);
    };
    if (!query(h.inventory_query_id, Q::inventory) || !query(h.consistency_query_id, Q::consistency_check))
    {
        return false;
    }
    if (scenario == 9u)
    {
        h.coverage = PlatformCoverage::limited;
        h.discovery = PlatformDiscovery::unsupported;
        h.adapters = h.sources = h.paths = h.displays = h.monitors = h.mode_catalogues = absent;
        candidate.queries[0].status = PlatformQueryStatus::unsupported;
        candidate.queries[0].reason = PlatformQueryReason::api_not_supported;
        candidate.queries[1].status = PlatformQueryStatus::blocked;
        candidate.queries[1].reason = PlatformQueryReason::dependency_missing;
        candidate.queries[1].blocked_by_query_id = h.inventory_query_id;
        candidate.queries[1].attempts = candidate.queries[1].call_count = 0u;
        --h.native_calls;
        return true;
    }
    candidate.queries[0].native_flags = candidate.queries[1].native_flags = platform::reports::randr_version(1u, 6u);
    if (!query(h.provider_query_id, Q::provider_inventory) || !query(h.monitor_query_id, Q::logical_monitors, S::report, 0u, 1u) ||
        !query(h.primary_query_id, Q::primary_output))
    {
        return false;
    }
    const bool reorder = scenario == 1u;
    const auto identity = [&](schema::SSpanReference& range, const I kind, const std::uint32_t query_id) noexcept
    {
        PlatformNativeIdentity row{};
        row.id = ++h.native_identities.count;
        row.kind = kind;
        row.query_id = query_id;
        row.text = { -1 };
        row.bytes = absent;
        row.address.xid = row.id + (reorder ? 200u : 100u);
        platform::reports::identity_permissions(row);
        range = { 1, static_cast<std::int32_t>(row.id - 1u), 1u };
        return candidate.identities.push_back(row);
    };
    PlatformDisplaySource source{};
    source.id = reorder ? 27u : 1u;
    source.active = source.desktop_attached = PlatformTruth::yes;
    if (!query(source.topology_query_id, Q::source_identity, S::source, source.id) ||
        !query(source.transform.query_id, Q::source_transform, S::source, source.id) ||
        !identity(source.identities, I::randr_crtc, source.topology_query_id))
    {
        return false;
    }
    source.desktop.query_id = source.topology_query_id;
    source.desktop.applicable_fields = source.desktop.expected_fields = source.desktop.known_fields = PlatformDesktopFields::rectangle;
    source.desktop.rectangle = { (((scenario == 5u) || (scenario == 15u)) ? -32 : 0), 0, 1920u, 1080u };
    source.transform.reflect_x = source.transform.reflect_y = PlatformTruth::no;
    source.transform.m00 = source.transform.m11 = source.transform.m22 = 65536;
    const auto fail_query = [&](const std::uint32_t id) noexcept
    {
        PlatformQueryResult& failure = candidate.queries[id - 1u];
        failure.status = PlatformQueryStatus::failed;
        failure.reason = PlatformQueryReason::native_failure;
        failure.error_domain = PlatformErrorDomain::x11;
        failure.native_error = 2u;
        h.coverage = PlatformCoverage::limited;
    };
    if ((scenario == 14u) || (scenario == 15u))
    {
        fail_query(source.transform.query_id);
        source.transform.m00 = source.transform.m11 = source.transform.m22 = 0;
    }
    if (scenario == 17u) source.transform.m02 = 65536;
    if (!candidate.sources.push_back(source)) return false;
    h.sources = h.paths = h.monitors = { 1, 0, 1u };
    h.displays = h.mode_catalogues = { 1, 0, 2u };
    PlatformDisplayModeValue mode{};
    mode.extent = { 1920u, 1080u };
    mode.scan = { PlatformScan::progressive, 0u };
    mode.timing = PlatformTiming::derived;
    mode.refresh = { PlatformRefreshPrecision::rational, 60000u, 1001u };
    mode.known_fields = platform::reports::randr_mode_fields;
    if ((scenario == 7u) || (scenario == 8u))
    {
        mode.timing = (scenario == 7u) ? PlatformTiming::absent : PlatformTiming::unusable;
        mode.known_fields &= ~PlatformModeFields::refresh;
        mode.refresh = {};
        if (scenario == 8u) h.coverage = PlatformCoverage::limited;
    }
    if (!candidate.modes.push_back(mode)) return false;
    PlatformDisplayPath path{};
    path.id = 1u;
    path.source_id = source.id;
    path.query_id = path.signal.query_id = source.topology_query_id;
    path.signal.extent = mode.extent;
    path.signal.scan = mode.scan;
    path.signal.rotation = { PlatformRotation::identity, 1u };
    path.signal.physical_refresh = mode.refresh;
    path.signal.timing = mode.timing;
    path.signal.applicable_fields = platform::reports::randr_signal_fields;
    path.signal.expected_fields = platform::reports::randr_signal_expected(mode.timing);
    path.signal.known_fields = path.signal.expected_fields;
    if (mode.timing == PlatformTiming::unusable) path.signal.known_fields &= ~PlatformSignalFields::physical_refresh;
    for (unsigned i = 0u; i < 2u; ++i)
    {
        const bool active = reorder ? (i == 1u) : !i;
        PlatformDisplay display{};
        display.id = i + (reorder ? 11u : 1u);
        display.available = PlatformTruth::yes;
        display.active = display.primary = active ? PlatformTruth::yes : PlatformTruth::no;
        display.label = { static_cast<std::int32_t>(candidate.text.append(((scenario == 16u) && active) ? "Changed" : "Identical label")) };
        if (!query(display.state_query_id, Q::display_identity, S::display, display.id, 1u) ||
            !query(display.properties_query_id, Q::output_properties, S::display, display.id) ||
            !identity(display.identities, I::randr_output, display.state_query_id))
        {
            return false;
        }
        display.label_query_id = display.state_query_id;
        display.connection_query_id = display.properties_query_id;
        if (active && ((scenario == 13u) || (scenario == 15u)))
        {
            fail_query(display.properties_query_id);
        }
        else if (!active || (scenario != 18u))
        {
            display.connection = { PlatformConnection::hdmi, 0u };
            display.non_desktop = PlatformTruth::no;
        }
        if (!candidate.displays.push_back(display))
        {
            return false;
        }
        PlatformModeCatalogue list{};
        list.id = list.display_id = display.id;
        list.scope = PlatformModeScope::display;
        list.query_id = display.state_query_id;
        list.identities = absent;
        list.applicable_fields = list.expected_fields = platform::reports::randr_mode_fields;
        list.modes = { 1, 0, 1u };
        if (active)
        {
            list.active_ordinal = 1u;
            path.display_id = display.id;
            if ((scenario != 6u) && (scenario != 10u))
            {
                list.preferred = { 1, 0, 1u };
                if (!candidate.preferred.push_back({ 1u }))
                {
                    return false;
                }
            }
        }
        else if (scenario == 3u)
        {
            candidate.queries[display.state_query_id - 1u].returned_count = 0u;
            list.modes = {};
        }
        else if ((scenario == 4u) || (scenario == 5u) || (scenario == 10u))
        {
            if (!query(list.query_id, Q::mode_catalogue, S::display, display.id))
            {
                return false;
            }
            fail_query(list.query_id);
            list.preferred = list.modes = absent;
            h.coverage = PlatformCoverage::limited;
        }
        if (!candidate.catalogues.push_back(list))
        {
            return false;
        }
        if ((scenario == 12u) ? active : ((scenario != 2u) || !active))
        {
            if (!candidate.members.push_back({ display.id }))
            {
                return false;
            }
        }
    }
    if (scenario == 11u)
    {
        PlatformQueryResult& failure = candidate.queries[h.monitor_query_id - 1u];
        failure.status = PlatformQueryStatus::failed;
        failure.reason = PlatformQueryReason::native_failure;
        failure.returned_count = 0u;
        h.monitors = absent;
        h.coverage = PlatformCoverage::limited;
        candidate.members = {};
        return candidate.paths.push_back(path);
    }
    PlatformLogicalMonitor monitor{};
    monitor.id = reorder ? 17u : 1u;
    monitor.primary = monitor.automatic = PlatformTruth::yes;
    monitor.query_id = h.monitor_query_id;
    monitor.rectangle = { 0, 0, 1920u, 1080u };
    monitor.members = { 1, 0, static_cast<std::uint32_t>(candidate.members.size()) };
    if (reorder) std::swap(candidate.queries[0], candidate.queries[2]);
    return candidate.paths.push_back(path) && candidate.monitors.push_back(monitor);
}

void baseline_randr_cases(tests::TTestContext& test, const unsigned group)
{
    const SAccess access = controlled_access();
    CAuditQuery query;
    TEST_EXPECT(test, query.begin(access));
    while (!query.finished()) TEST_EXPECT(test, query.advance(access));
    const auto load = [&](const unsigned scenario, CBaselineReport& report)
    {
        platform::runtime::SReportCandidate candidate;
        CBakedDocumentBlock bytes;
        schema::SDataOperationDiagnostic diagnostic;
        return randr_platform(candidate, scenario) && compose_baseline(query.facts(), { 71u, (scenario + 1u) }, bytes, &candidate) &&
            (report.open(bytes.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid);
    };
    CBaselineReport previous;
    TEST_EXPECT(test, load(0u, previous));
    if (!previous.view().is_ready()) return;
    TEST_EXPECT(test, baseline_usability(previous.view()).usable);
    for (unsigned scenario = (group * 3u) + 1u; scenario <= ((group + 1u) * 3u); ++scenario)
    {
        std::printf("Historical RandR scenario %u\n", scenario);
        CBaselineReport current;
        TEST_EXPECT(test, load(scenario, current));
        if (!current.view().is_ready()) continue;
        const bool usable = (scenario != 4u) && (scenario != 5u) && (scenario != 8u) &&
            (scenario != 10u) && (scenario != 11u) && ((scenario < 13u) || (scenario > 15u));
        if (scenario == 12u)
        {
            // Same member count, different observed output.
            previous.clear();
            TEST_EXPECT(test, load(2u, previous));
        }
        TEST_EXPECT(test, (baseline_usability(current.view()).usable == usable));
        SBaselineComparison result;
        compare(test, previous, current, result);
        TEST_EXPECT(test, (result.complete && result.has_unresolved && !result.invalidate_prior_environment));
        TEST_EXPECT(test, (result.has_changes == (scenario != 1u)));
        bool membership{}, modes{}, geometry{}, label{}, matrix{}, coverage{}, other{};
        for (std::size_t i = 0u; i < result.differences.size(); ++i)
        {
            const SBaselineDifference& difference = result.differences[i];
            if (difference.change == EBaselineChange::unresolved)
            {
                continue;
            }
            const char* const name = baseline_field_name(difference.field);
            membership |= std::strcmp(name, "monitors") == 0;
            modes |= std::strcmp(name, "modes") == 0;
            geometry |= std::strcmp(name, "desktop") == 0;
            label |= std::strcmp(name, "label") == 0;
            matrix |= std::strcmp(name, "transform") == 0;
            coverage |= difference.change == EBaselineChange::coverage;
            other |= (difference.change != EBaselineChange::coverage) && (std::strcmp(name, "desktop") != 0);
        }
        if ((scenario == 2u) || (scenario == 12u))
        {
            TEST_EXPECT(test, membership);
        }
        if ((scenario == 11u) || (scenario >= 13u))
        {
            TEST_EXPECT(test, !membership);
        }
        if (((scenario >= 13u) && (scenario <= 15u)) || (scenario == 18u))
        {
            TEST_EXPECT(test, (coverage && !other && (geometry == (scenario == 15u))));
        }
        if (scenario == 16u) TEST_EXPECT(test, label);
        if (scenario == 17u) TEST_EXPECT(test, matrix);
        if (scenario == 10u) TEST_EXPECT(test, modes);
        if ((scenario == 3u) || (scenario == 6u))
        {
            TEST_EXPECT(test, modes);
        }
        if ((scenario == 4u) || (scenario == 5u))
        {
            TEST_EXPECT(test, (!modes && (geometry == (scenario == 5u))));
        }
    }
}

// Equal text under distinct historical kinds cannot establish either
// correspondence or replacement.
static void incomparable_paths(tests::TTestContext& test, SAuditFacts& facts)
{
    CBaselineReport reports[3];
    for (unsigned i = 0u; i < 3u; ++i)
    {
        platform::runtime::SReportCandidate native;
        if (!baseline_platform(native))
        {
            TEST_EXPECT(test, false);
            return;
        }
        if (i == 2u)
        {
            // A second value of the same kind disagrees with the first.
            native.identities[6].kind = native.identities[5].kind;
            native.identities[6].query_id = native.identities[5].query_id;
        }
        else
        {
            if (i)
            {
                const schema::STextReference text = native.identities[5].text;
                native.identities[5] = native.identities[6];
                native.identities[5].id = 6u;
                native.identities[5].text = text;
            }
            TEST_EXPECT(test, native.identities.resize(6u));
            --native.header.native_identities.count;
            --native.displays[0].identities.count;
        }
        CBakedDocumentBlock bytes;
        schema::SDataOperationDiagnostic diagnostic;
        TEST_EXPECT(test, compose_baseline(facts, { 71u, (i + 1u) }, bytes, &native));
        TEST_EXPECT(test, (reports[i].open(bytes.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid));
        if (i)
        {
            SBaselineComparison result;
            compare(test, reports[0], reports[i], result);
            TEST_EXPECT(test, (result.complete && result.has_unresolved && !result.has_changes));
        }
    }
}

void baseline_platform_cases(tests::TTestContext& test, const unsigned group)
{
    const SAccess access = controlled_access();
    CAuditQuery query;
    TEST_EXPECT(test, query.begin(access));
    for (unsigned step = 0u; !query.finished() && (step < 1000u); ++step) TEST_EXPECT(test, query.advance(access));
    if (!query.finished()) return;
    const unsigned first = group << 2u;
    if (group == 3u) incomparable_paths(test, query.facts());
    const unsigned end = std::min(13u, (first + 4u));
    for (unsigned scenario = first; scenario < end; ++scenario)
    {
        std::printf("Baseline Platform scenario %u\n", scenario);
        platform::runtime::SReportCandidate native;
        const unsigned subsidiary = scenario ? (((scenario - 1u) % 6u) + 1u) : 0u;
        TEST_EXPECT(test, baseline_platform(native, subsidiary, (scenario > 6u)));
        CBakedDocumentBlock bytes;
        const bool composed = compose_baseline(query.facts(), { 71u, 1u }, bytes, &native);
        TEST_EXPECT(test, composed);
        if (!composed) continue;
        CBaselineReport checked;
        schema::SDataOperationDiagnostic diagnostic;
        const EBaselineValidation valid = checked.open(bytes.buffer_bytes().const_view(), diagnostic);
        TEST_EXPECT(test, (valid == EBaselineValidation::valid));
        if (valid != EBaselineValidation::valid) continue;
        TEST_EXPECT(test, baseline_field_coverage(*checked.view().types()));
        const SBaselineUsability usable = baseline_usability(checked.view());
        const bool expected = !scenario || (scenario >= 5u);
        TEST_EXPECT(test, ((usable.usable == expected) && (usable.platform_complete == expected) && (usable.topology_known == expected)));
        SBaselineComparison comparison;
        compare(test, checked, checked, comparison);
        TEST_EXPECT(test, (comparison.complete && !comparison.has_changes));
    }
}

static void compare(tests::TTestContext& test, const CBaselineReport& previous, const CBaselineReport& fresh,
    SBaselineComparison& result, const schema::SDataOperationLimits limits, const unsigned cancel_at)
{
    CBaselineComparison comparison;
    const bool begun = comparison.begin(&previous, fresh, limits);
    TEST_EXPECT(test, (begun || comparison.finished()));
    for (unsigned step = 0u; !comparison.finished() && (step < 100000u); ++step)
    {
        if (step == cancel_at) comparison.cancel();
        (void)comparison.advance();
    }
    TEST_EXPECT(test, (comparison.finished() && comparison.take_result(result)));
    TEST_EXPECT(test, !comparison.take_result(result));
    std::printf("Baseline comparison complete %u changes %u unresolved %u differences %zu work %llu reason %u limit %u\n",
        result.complete, result.has_changes, result.has_unresolved, result.differences.size(),
        static_cast<unsigned long long>(result.work_used), static_cast<unsigned>(result.diagnostic.reason),
        static_cast<unsigned>(result.diagnostic.limit));
}

void baseline_cpu_cases(tests::TTestContext& test)
{
    {
        CBaselineComparison comparison;
        CBaselineReport absent;
        SBaselineComparison rejected;
        TEST_EXPECT(test, (!comparison.begin(nullptr, absent) && comparison.take_result(rejected)));
        TEST_EXPECT(test, (!rejected.complete && rejected.has_unresolved &&
            (rejected.diagnostic.reason == schema::EDataOperationReason::invalid_input)));
        TEST_EXPECT(test, !comparison.take_result(rejected));
    }
    const SAccess access = controlled_access();
    CAuditQuery query;
    TEST_EXPECT(test, query.begin(access));
    for (unsigned step = 0u; !query.finished() && (step < 1000u); ++step)
    {
        TEST_EXPECT(test, query.advance(access));
    }
    TEST_EXPECT(test, (query.finished() && query.facts().complete));
    if (!query.finished() || !query.facts().complete)
    {
        return;
    }
    CBakedDocumentBlock bytes;
    TEST_EXPECT(test, compose_baseline(query.facts(), { 71u, 1u }, bytes));
    CBaselineReport previous;
    schema::SDataOperationDiagnostic diagnostic;
    TEST_EXPECT(test, (previous.open(bytes.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid));
    if (!previous.provenance().owner) return;
    TEST_EXPECT(test, baseline_field_coverage(*previous.view().types()));
    TEST_EXPECT(test, !baseline_usability(previous.view()).usable);
    bytes = {};
    TEST_EXPECT(test, previous.view().is_ready());
    for (unsigned scenario = 0u; scenario < 8u; ++scenario)
    {
        std::printf("Baseline CPU scenario %u\n", scenario);
        query.facts().devices[0].properties.driverVersion = (scenario == 1u) ? 9u : 7u;
        query.facts().devices[0].identity.deviceUUID[0] = (scenario == 2u) ? 12u : 11u;
        TEST_EXPECT(test, compose_baseline(query.facts(), { 92u, 37u }, bytes));
        CBaselineReport fresh;
        TEST_EXPECT(test, (fresh.open(bytes.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid));
        schema::SDataOperationLimits limits;
        if (scenario == 3u) limits.work_credits = 1u;
        if (scenario == 4u) limits.records = 1u;
        if (scenario == 5u) limits.owned_bytes = 1u;
        if (scenario == 6u) limits.inspected_source_bytes = 1u;
        SBaselineComparison result;
        compare(test, previous, fresh, result, limits, (scenario == 7u) ? 4u : UINT_MAX);
        if (scenario == 0u)
        {
            TEST_EXPECT(test, (result.complete && !result.has_changes && result.has_unresolved && !result.no_baseline));
        }
        else if (scenario < 3u)
        {
            TEST_EXPECT(test, (result.complete && result.has_changes && result.has_unresolved && result.invalidate_prior_environment));
            TEST_EXPECT(test, (!result.differences.is_empty() && !result.impacts.is_empty() && !result.values.is_empty()));
        }
        else TEST_EXPECT(test, (!result.complete && result.has_unresolved));
        bytes = {};
    }
    TEST_EXPECT(test, copy_audit_block(previous.bytes(), bytes, diagnostic));
    for (unsigned scenario = 0u; scenario < 5u; ++scenario)
    {
        CBaselineReport checked;
        schema::SDataOperationLimits limits;
        if (scenario == 0u) limits.work_credits = 1u;
        if (scenario == 1u) limits.owned_bytes = 1u;
        if (scenario == 2u) limits.inspected_source_bytes = 1u;
        if (scenario == 3u) limits.result_bytes = 1u;
        if (scenario == 4u) bytes.buffer_bytes().data()[0] ^= 0xffu;
        const EBaselineValidation result = checked.open(bytes.buffer_bytes().const_view(), diagnostic, limits);
        TEST_EXPECT(test, (result == ((scenario < 4u) ? EBaselineValidation::unresolved : EBaselineValidation::rejected)));
        TEST_EXPECT(test, !checked.provenance().owner);
    }
}

static void comparison_ownership(tests::TTestContext& test, const CBaselineReport& previous, const CBaselineReport& fresh)
{
    tests::TAllocationFailureFixture requests;
    memory::CMemoryAllocator allocator{ &requests, tests::allocate_with_failure, tests::deallocate_test_memory };
    memory::CMemoryContext parent{ allocator };
    {
        tests::TMemoryContextScope scope{ &parent };
        CBaselineComparison comparison;
        TEST_EXPECT(test, comparison.begin(&previous, fresh));
        const std::uint64_t bytes = parent.get_live_allocated_bytes();
        TEST_EXPECT(test, ((parent.get_live_allocation_count() == 1u) && (bytes != 0u)));
        TEST_EXPECT(test, !comparison.begin(&previous, fresh));
        comparison.cancel();
        SBaselineComparison result;
        TEST_EXPECT(test, (!comparison.advance() && comparison.take_result(result)));
        TEST_EXPECT(test, (!result.complete && result.has_unresolved && (result.work_used == 0u) &&
            (result.peak_storage == bytes) && parent.is_attribution_empty()));

        schema::SDataOperationLimits limits;
        limits.owned_bytes = bytes - 1u;
        TEST_EXPECT(test, (!comparison.begin(&previous, fresh, limits) && comparison.take_result(result)));
        TEST_EXPECT(test, ((result.diagnostic.limit == schema::EDataOperationLimit::owned_bytes) &&
            (result.diagnostic.requested == bytes) && parent.is_attribution_empty()));

        // The comparison and both private snapshots are gone when compare returns.
        compare(test, previous, fresh, result);
        TEST_EXPECT(test, (result.complete && (result.peak_storage > bytes) && (result.work_used != 0u)));
        TEST_EXPECT(test, ((result.differences.memory_attribution().source == &parent) &&
            (result.impacts.memory_attribution().source == &parent) && (result.values.memory_attribution().source == &parent)));
        TEST_EXPECT(test, (!result.impacts.is_empty() && (result.impacts[0].difference < result.differences.size())));
    }
    TEST_EXPECT(test, parent.is_attribution_empty());
}

void baseline_allocation_cases(tests::TTestContext& test, const bool loading)
{
    const SAccess access = controlled_access();
    CAuditQuery query;
    TEST_EXPECT(test, query.begin(access));
    for (unsigned step = 0u; !query.finished() && (step < 1000u); ++step) TEST_EXPECT(test, query.advance(access));
    CBakedDocumentBlock bytes;
    TEST_EXPECT(test, compose_baseline(query.facts(), { 71u, 1u }, bytes));
    CBaselineReport previous, fresh;
    schema::SDataOperationDiagnostic diagnostic;
    TEST_EXPECT(test, (previous.open(bytes.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid));
    bytes = {};
    query.facts().devices[0].properties.driverVersion = 23u;
    TEST_EXPECT(test, compose_baseline(query.facts(), { 71u, 2u }, bytes));
    TEST_EXPECT(test, (fresh.open(bytes.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid));
    for (unsigned index = 0u; index < 40u; ++index)
    {
        tests::TAllocationFailureFixture failure;
        failure.fail_on = index;
        memory::CMemoryAllocator allocator{ &failure, &tests::allocate_with_failure, &tests::deallocate_test_memory };
        memory::CMemoryContext context{ allocator };
        {
            tests::TMemoryContextScope scope{ &context };
            if (loading)
            {
                CBaselineReport checked;
                const EBaselineValidation result = checked.open(bytes.buffer_bytes().const_view(), diagnostic);
                TEST_EXPECT(test, (result == (failure.failed ? EBaselineValidation::unresolved : EBaselineValidation::valid)));
            }
            else
            {
                SBaselineComparison result;
                compare(test, previous, fresh, result);
                TEST_EXPECT(test, (failure.failed ? (!result.complete && result.has_unresolved) :
                    (result.complete && result.has_changes && result.invalidate_prior_environment)));
                if (index == 0u)
                {
                    TEST_EXPECT(test, (failure.failed && (result.diagnostic.reason == schema::EDataOperationReason::allocation_failed)));
                }
            }
        }
        TEST_EXPECT(test, context.is_attribution_empty());
    }
    if (!loading)
    {
        comparison_ownership(test, previous, fresh);
        schema::SDataOperationLimits limits;
        limits.result_bytes = 1u;
        SBaselineComparison result;
        compare(test, previous, fresh, result, limits);
        TEST_EXPECT(test, (!result.complete && result.has_unresolved && result.has_unstored_impact));
    }
}

static void remap_platform(platform::runtime::SReportCandidate& native) noexcept
{
    const auto id = [](std::uint32_t& value) noexcept { if (value) value += 100u; };
    id(native.header.inventory_query_id);
    id(native.header.consistency_query_id);
    for (std::size_t i = 0u; i < native.queries.size(); ++i)
    {
        auto& row = native.queries[i];
        id(row.id);
        id(row.subject_id);
        id(row.blocked_by_query_id);
        row.elapsed_ns = 19u;
    }
    for (std::size_t i = 0u; i < native.identities.size(); ++i)
    {
        id(native.identities[i].id);
        id(native.identities[i].query_id);
    }
    auto& adapter = native.adapters[0];
    id(adapter.id);
    id(adapter.label_query_id);
    id(adapter.discovery_query_id);
    auto& source = native.sources[0];
    id(source.id);
    id(source.adapter_id);
    id(source.topology_query_id);
    id(source.annotation_query_id);
    id(source.desktop.query_id);
    id(source.current_settings.query_id);
    auto& display = native.displays[0];
    id(display.id);
    id(display.adapter_id);
    id(display.label_query_id);
    id(display.state_query_id);
    id(display.connection_query_id);
    auto& path = native.paths[0];
    id(path.id);
    id(path.source_id);
    id(path.display_id);
    id(path.query_id);
    id(path.signal.query_id);
    id(path.desktop_image.query_id);
    for (std::size_t i = 0u; i < native.catalogues.size(); ++i)
    {
        auto& catalogue = native.catalogues[i];
        id(catalogue.id);
        id(catalogue.adapter_id);
        id(catalogue.source_id);
        id(catalogue.display_id);
        id(catalogue.query_id);
        catalogue.modes.first = catalogue.modes.first ? 0 : 1;
    }
    std::swap(native.modes[0], native.modes[1]);
    std::swap(native.catalogues[0], native.catalogues[1]);
    for (std::size_t i = 0u; i < (native.queries.size() >> 1u); ++i)
    {
        std::swap(native.queries[i], native.queries[(native.queries.size() - 1u) - i]);
    }
    native.header.platform_instance = 771u;
    native.header.capture_id = 793u;
    native.header.capture_begin_ns = 11u;
    native.header.capture_end_ns = 99u;
}

static bool second_geometry_display(platform::runtime::SReportCandidate& candidate)
{
    using namespace platform_report_v1;
    const auto query_id = [](const std::uint32_t original) noexcept
    {
        switch (original)
        {
            case 6u: return 14u;
            case 7u: return 15u;
            case 10u: return 16u;
            case 11u: return 17u;
            case 12u: return 18u;
            case 13u: return 19u;
            default: return original;
        }
    };
    for (const std::uint32_t old : { 6u, 7u, 10u, 11u, 12u, 13u })
    {
        PlatformQueryResult query = candidate.queries[old - 1u];
        query.id = query_id(old);
        query.subject_id += (query.subject_kind == PlatformSubjectKind::mode_catalogue) ? 2u : 1u;
        if (!candidate.queries.push_back(query))
        {
            return false;
        }
        candidate.header.native_calls += query.call_count;
    }
    PlatformDisplaySource source = candidate.sources[0];
    PlatformDisplay display = candidate.displays[0];
    for (const bool target : { false, true })
    {
        const schema::SSpanReference previous = target ? display.identities : source.identities;
        schema::SSpanReference& identities = target ? display.identities : source.identities;
        identities.first = static_cast<std::int32_t>(candidate.identities.size());
        for (std::uint32_t index = 0u; index < previous.count; ++index)
        {
            PlatformNativeIdentity identity = candidate.identities[previous.first + index];
            identity.id = static_cast<std::uint32_t>(candidate.identities.size()) + 1u;
            identity.query_id = query_id(identity.query_id);
            if (identity.bytes.count)
            {
                const std::int32_t first = static_cast<std::int32_t>(candidate.bytes.size());
                for (std::uint32_t byte = 0u; byte < identity.bytes.count; ++byte)
                {
                    const auto value = candidate.bytes[identity.bytes.first + byte];
                    if (!candidate.bytes.push_back(value))
                    {
                        return false;
                    }
                }
                // Same adapter LUID, distinct source/target ID in the final word.
                candidate.bytes[first + 8].value = 1u;
                identity.bytes.first = first;
            }
            else
            {
                const char* const name = target ? ((index == 1u) ? "second-monitor-path" : "second-monitor-interface") : "second-source-name";
                identity.text.string_value_id = static_cast<std::int32_t>(candidate.text.append(name));
                if (identity.text.string_value_id <= 0)
                {
                    return false;
                }
            }
            if (!candidate.identities.push_back(identity))
            {
                return false;
            }
        }
    }
    source.id = display.id = 2u;
    source.current_settings.query_id = query_id(source.current_settings.query_id);
    display.label_query_id = query_id(display.label_query_id);
    source.desktop.rectangle.x = source.current_settings.rectangle.x = 1920;
    PlatformDisplayPath path = candidate.paths[0];
    path.id = path.source_id = path.display_id = 2u;
    if (!candidate.sources.push_back(source) || !candidate.displays.push_back(display) || !candidate.paths.push_back(path))
    {
        return false;
    }
    for (std::uint32_t index = 0u; index < 2u; ++index)
    {
        PlatformModeCatalogue catalogue = candidate.catalogues[index];
        catalogue.id += 2u;
        catalogue.source_id = 2u;
        catalogue.query_id = query_id(catalogue.query_id);
        // Canonical reports share equal mode lists in the same query context.
        if (!candidate.catalogues.push_back(catalogue))
        {
            return false;
        }
    }
    candidate.header.sources.count = candidate.header.displays.count = candidate.header.paths.count = 2u;
    candidate.header.mode_catalogues.count = 4u;
    candidate.header.queries.count = static_cast<std::uint32_t>(candidate.queries.size());
    candidate.header.native_identities.count = static_cast<std::uint32_t>(candidate.identities.size());
    return true;
}

void pipeline_geometry_comparison(tests::TTestContext& test, SBaselineComparison& result, const unsigned variant)
{
    const SAccess access = controlled_access();
    CAuditQuery query;
    TEST_EXPECT(test, query.begin(access));
    for (unsigned step = 0u; !query.finished() && (step < 1000u); ++step) TEST_EXPECT(test, query.advance(access));
    platform::runtime::SReportCandidate original, changed;
    TEST_EXPECT(test, (baseline_platform(original) && baseline_platform(changed)));
    if (variant == 4u) TEST_EXPECT(test, second_geometry_display(original) && second_geometry_display(changed));
    CBakedDocumentBlock bytes;
    CBaselineReport previous, current;
    schema::SDataOperationDiagnostic diagnostic;
    TEST_EXPECT(test, compose_baseline(query.facts(), { 71u, 1u }, bytes, &original));
    TEST_EXPECT(test, previous.open(bytes.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid);
    bytes = {};
    changed.sources[0].desktop.rectangle.width += 160u;
    changed.sources[0].current_settings.rectangle.width += 160u;
    changed.paths[0].signal.extent.width += 160u;
    if (variant == 4u)
    {
        changed.sources[1].desktop.rectangle.width += 320u;
        changed.sources[1].current_settings.rectangle.width += 320u;
        changed.paths[1].signal.extent.width += 320u;
    }
    if (variant == 1u) changed.sources[0].current_settings.bits_per_pixel = 24u;
    if (variant == 2u)
    {
        changed.sources[0].desktop.known_fields &= ~platform_report_v1::PlatformDesktopFields::rectangle;
        changed.sources[0].desktop.rectangle = {};
    }
    if (variant == 3u) changed.sources[0].primary = platform_report_v1::PlatformTruth::yes;
    const bool composed = compose_baseline(query.facts(), { 71u, 2u }, bytes, &changed);
    TEST_EXPECT(test, composed);
    if (!composed) return;
    TEST_EXPECT(test, current.open(bytes.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid);
    compare(test, previous, current, result);
}

void pipeline_geometry_cases(tests::TTestContext& test)
{
    for (unsigned variant = 0u; variant < 5u; ++variant)
    {
        SBaselineComparison result;
        pipeline_geometry_comparison(test, result, variant);
        TEST_EXPECT(test, result.complete && !result.differences.is_empty());
    }
}

void baseline_changes_cases(tests::TTestContext& test, const unsigned group)
{
    using namespace platform_report_v1;
    const SAccess access = controlled_access();
    CAuditQuery query;
    TEST_EXPECT(test, query.begin(access));
    for (unsigned step = 0u; !query.finished() && (step < 1000u); ++step) TEST_EXPECT(test, query.advance(access));
    platform::runtime::SReportCandidate original;
    TEST_EXPECT(test, baseline_platform(original));
    CBakedDocumentBlock bytes;
    TEST_EXPECT(test, compose_baseline(query.facts(), { 71u, 1u }, bytes, &original));
    CBaselineReport previous;
    schema::SDataOperationDiagnostic diagnostic;
    TEST_EXPECT(test, (previous.open(bytes.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid));
    bytes = {};
    const unsigned first = group << 2u;
    for (unsigned scenario = first; scenario < (first + 4u); ++scenario)
    {
        std::printf("Baseline changes scenario %u\n", scenario);
        platform::runtime::SReportCandidate native;
        const unsigned subsidiary = (scenario == 10u) ? 2u : ((scenario == 11u) ? 5u :
            ((scenario == 16u) ? 1u : ((scenario == 17u) ? 3u : 0u)));
        TEST_EXPECT(test, baseline_platform(native, subsidiary, (subsidiary && (subsidiary <= 4u))));
        query.facts().devices[0].properties.driverVersion = ((scenario == 10u) || (scenario == 11u)) ? 23u : 7u;
        query.facts().devices[0].identity.deviceUUID[0] = (scenario == 15u) ? 12u : 11u;
        query.facts().devices[0].identity.deviceLUID[0] = (scenario == 7u) ? 32u : 31u;
        switch (scenario)
        {
            case 0u:
            {
                remap_platform(native);
                break;
            }
            case 1u:
            {
                native.modes[1].refresh.numerator = 120u;
                native.modes[1].refresh.denominator = 2u;
                break;
            }
            case 2u:
            {
                native.displays[0].label = { static_cast<std::int32_t>(native.text.append("Renamed display")) };
                break;
            }
            case 3u:
            {
                native.modes[0].extent.width = 1921u;
                break;
            }
            case 4u:
            {
                native.modes[1].refresh.numerator = 60000u;
                native.modes[1].refresh.denominator = 1001u;
                break;
            }
            case 5u:
            {
                native.catalogues[0].orientation_filter = { PlatformRotation::identity, 0u };
                break;
            }
            case 6u:
            {
                native.modes[0].known_fields |= PlatformModeFields::scaling;
                native.modes[0].scaling = { PlatformScaling::preferred, 0u };
                break;
            }
            case 7u:
            {
                native.bytes[0].value = native.bytes[8].value = native.bytes[20].value = 32u;
                break;
            }
            case 8u: case 9u:
            {
                native.identities[5].text = { static_cast<std::int32_t>(native.text.append("changed-monitor-path")) };
                if (scenario == 9u)
                {
                    native.identities[6].text = { static_cast<std::int32_t>(native.text.append("changed-monitor-interface")) };
                }
                break;
            }
            case 10u:
            {
                // Missing scoped source evidence alone need not prevent endpoint
                // correspondence. Add conflicting persistent display evidence.
                native.identities[4].text = { static_cast<std::int32_t>(native.text.append("conflicting-monitor-path")) };
                break;
            }
            case 11u:
            {
                native.queries[7].status = PlatformQueryStatus::failed;
                native.queries[7].reason = PlatformQueryReason::access_denied;
                native.queries[7].native_error = 5u;
                break;
            }
            case 12u:
            {
                native.header.coverage = PlatformCoverage::limited;
                native.modes[0].extent.width = 1921u;
                break;
            }
            case 13u:
            {
                native.header.coverage = PlatformCoverage::limited;
                native.queries[0].native_flags = native.queries[1].native_flags = 0x11u;
                break;
            }
            case 14u:
            {
                ++native.queries[0].attempts;
                ++native.queries[0].call_count;
                ++native.header.native_calls;
                ++native.header.capture_attempts;
                break;
            }
            case 15u:
            {
                break;
            }
            case 16u: case 17u:
            {
                break;
            }
            case 18u:
            {
                native.identities[1].text = { static_cast<std::int32_t>(native.text.append("different-adapter-path")) };
                break;
            }
            case 19u:
            {
                native.identities[5].text = { static_cast<std::int32_t>(native.text.append("conflicting-monitor-path")) };
                native.displays[0].label = { static_cast<std::int32_t>(native.text.append("Uncorrelated label")) };
                break;
            }
        }
        const bool composed = compose_baseline(query.facts(), { 97u, 3u }, bytes, &native);
        TEST_EXPECT(test, composed);
        if (!composed) continue;
        CBaselineReport fresh;
        const EBaselineValidation valid = fresh.open(bytes.buffer_bytes().const_view(), diagnostic);
        TEST_EXPECT(test, (valid == EBaselineValidation::valid));
        bytes = {};
        if (valid != EBaselineValidation::valid) continue;
        TEST_EXPECT(test, (baseline_usability(fresh.view()).usable == ((scenario < 11u) || (scenario > 13u))));
        SBaselineComparison result;
        compare(test, previous, fresh, result);
        const bool equal = (scenario < 2u) || (scenario == 7u) || (scenario == 14u);
        const bool unresolved = (scenario == 8u) || (scenario == 10u) || (scenario == 11u) ||
            (scenario == 12u) || (scenario == 13u) || (scenario >= 15u);
        TEST_EXPECT(test, (result.complete && (result.has_changes == (!equal && (scenario != 8u) && (scenario < 18u))) &&
            (result.has_unresolved == unresolved)));
        TEST_EXPECT(test, (result.invalidate_prior_environment == ((scenario == 10u) || (scenario == 11u) || (scenario == 15u))));
        TEST_EXPECT(test, (result.rebuild == SBaselineComparison::ERebuild::not_applicable));
        bool known_mode{};
        for (std::size_t i = 0u; i < result.differences.size(); ++i)
        {
            const SBaselineDifference& difference = result.differences[i];
            if ((difference.subject == EBaselineSubject::catalogue) && (difference.change != EBaselineChange::unresolved)) known_mode = true;
            if (scenario >= 16u)
            {
                TEST_EXPECT(test, ((difference.subject == EBaselineSubject::report) || (difference.change == EBaselineChange::unresolved)));
            }
        }
        if (scenario == 12u) TEST_EXPECT(test, known_mode);
    }
}

static bool multiset_facts(SAuditFacts& facts) noexcept
{
    SAuditDevice& device = facts.devices[0];
    device.memory.memoryHeapCount = 2u;
    device.memory.memoryTypeCount = VK_MAX_MEMORY_TYPES;
    device.memory.memoryHeaps[1] = { UINT64_C(512) << 20u, 0u };
    device.memory.memoryTypes[1] = { VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 1u };
    for (std::uint32_t i = 2u; i < VK_MAX_MEMORY_TYPES; ++i)
    {
        const VkMemoryPropertyFlags flags = (i & 1u) ? VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT : VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
        device.memory.memoryTypes[i] = { flags, 0u };
    }
    SAuditQueue queue = facts.queues[0];
    queue.index = 1u;
    queue.value.queueFlags = VK_QUEUE_TRANSFER_BIT;
    device.queue_count = 2u;
    return facts.queues.push_back(queue);
}

void baseline_device_cases(tests::TTestContext& test)
{
    platform::runtime::SReportCandidate native;
    TEST_EXPECT(test, baseline_platform(native));
    CBaselineReport previous;
    schema::SDataOperationDiagnostic diagnostic;
    for (unsigned scenario = 0u; scenario < 5u; ++scenario)
    {
        std::printf("Baseline device inventory scenario %u\n", scenario);
        const SAccess access = controlled_inventory((scenario < 3u) ? 2u : (4u - scenario));
        CAuditQuery query;
        TEST_EXPECT(test, query.begin(access));
        while (!query.finished()) TEST_EXPECT(test, query.advance(access));
        SAuditFacts& facts = query.facts();
        if (scenario < 3u)
        {
            facts.devices[1].identity.deviceUUID[0] = 22u;
            facts.devices[1].identity.deviceLUID[0] = 32u;
            facts.devices[1].properties.driverVersion = 12u;
            if (scenario == 1u)
            {
                // IDs are canonical ordinals in this schema. Re-enumeration
                // assigns different IDs to the same UUID-owned facts.
                std::swap(facts.devices[0].identity, facts.devices[1].identity);
                std::swap(facts.devices[0].properties, facts.devices[1].properties);
            }
            if (scenario == 2u) facts.devices[1].identity.deviceUUID[0] = 11u;
        }
        CBakedDocumentBlock bytes;
        TEST_EXPECT(test, compose_baseline(facts, { 71u, scenario + 1u }, bytes, &native));
        CBaselineReport fresh;
        TEST_EXPECT(test, (fresh.open(bytes.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid));
        if (!fresh.view().is_ready()) return;
        if (!scenario)
        {
            TEST_EXPECT(test, (previous.open(bytes.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid));
            continue;
        }
        SBaselineComparison result;
        compare(test, previous, fresh, result);
        TEST_EXPECT(test, result.complete);
        if (scenario == 1u)
        {
            TEST_EXPECT(test, (!result.has_changes && !result.has_unresolved));
        }
        else if (scenario == 2u)
        {
            TEST_EXPECT(test, (result.has_unresolved && !result.invalidate_prior_environment));
        }
        else
        {
            TEST_EXPECT(test, (result.has_changes && result.invalidate_prior_environment));
        }
    }
}

void baseline_global_cases(tests::TTestContext& test, const unsigned group)
{
    const bool duplicate = (group & 1u) != 0u;
    const unsigned category = group >> 1u;
    for (unsigned scenario = 0u; scenario < ((category == 2u) ? 9u : 8u); ++scenario)
    {
        std::printf("Baseline global category %u duplicate %u scenario %u\n", category, static_cast<unsigned>(duplicate), scenario);
        CBaselineReport reports[2];
        for (unsigned side = 0u; side < 2u; ++side)
        {
            const SAccess access = controlled_inventory(duplicate ? 2u : 1u);
            CAuditQuery query;
            TEST_EXPECT(test, query.begin(access));
            while (!query.finished()) TEST_EXPECT(test, query.advance(access));
            SAuditFacts& facts = query.facts();
            if (category == 2u)
            {
                facts.config.diagnostics = EDiagnostics::required;
                facts.validation_attempts = 1u;
                VkLayerProperties layer{};
                std::memcpy(layer.layerName, "VK_LAYER_KHRONOS_validation", sizeof("VK_LAYER_KHRONOS_validation"));
                layer.specVersion = VK_API_VERSION_1_1;
                layer.implementationVersion = 17u;
                TEST_EXPECT(test, facts.layers.push_back(layer));
            }
            if ((scenario == 6u) || (scenario == 7u))
            {
                std::uint32_t& attempts = (category == 0u) ? facts.layer_attempts :
                    ((category == 1u) ? facts.global_attempts : facts.validation_attempts);
                attempts = (scenario == 6u) ? 0u : (facts.limits.attempts + 1u);
            }
            if (scenario == 8u) facts.config.diagnostics = EDiagnostics::off;
            if (facts.config.diagnostics == EDiagnostics::required)
            {
                SAuditExtension debug{};
                constexpr char name[] = VK_EXT_DEBUG_UTILS_EXTENSION_NAME;
                std::memcpy(debug.value.extensionName, name, sizeof(name));
                debug.value.specVersion = 1u;
                debug.enabled = true;
                TEST_EXPECT(test, facts.extensions.push_back(debug));
                std::rotate(facts.extensions.data(), (facts.extensions.data() + facts.extensions.size() - 1u),
                    (facts.extensions.data() + facts.extensions.size()));
                for (std::size_t i = 0u; i < facts.devices.size(); ++i) ++facts.devices[i].extension_first;
            }
            for (std::size_t i = 0u; i < facts.devices.size(); ++i)
            {
                if (!duplicate) std::memset(facts.devices[i].identity.deviceUUID, 0, VK_UUID_SIZE);
                else facts.devices[i].identity.deviceUUID[0] = 11u;
            }
            const bool unknown_revision = (scenario == 6u) || (scenario == 7u);
            const bool present = unknown_revision || (side == ((scenario == 1u) ? 1u : 0u));
            if (present && !category)
            {
                VkLayerProperties layer{};
                std::memcpy(layer.layerName, "VK_LAYER_baseline_fixture", sizeof("VK_LAYER_baseline_fixture"));
                layer.specVersion = VK_API_VERSION_1_1;
                layer.implementationVersion = 17u + (unknown_revision ? side : 0u);
                TEST_EXPECT(test, facts.layers.push_back(layer));
            }
            if (present && category)
            {
                SAuditExtension extension{};
                extension.source = category - 1u;
                std::memcpy(extension.value.extensionName, "VK_EXT_baseline_fixture", sizeof("VK_EXT_baseline_fixture"));
                extension.value.specVersion = 7u + (unknown_revision ? side : 0u);
                TEST_EXPECT(test, facts.extensions.push_back(extension));
                std::rotate(facts.extensions.data(), (facts.extensions.data() + facts.extensions.size() - 1u),
                    (facts.extensions.data() + facts.extensions.size()));
                for (std::size_t i = 0u; i < facts.devices.size(); ++i) ++facts.devices[i].extension_first;
            }
            if (scenario >= 2u)
            {
                facts.complete = false;
                for (std::size_t i = 0u; i < facts.queries.size(); ++i)
                {
                    SAuditQuery& value = facts.queries[i];
                    if (((scenario == 2u) && (value.kind == EQueryKind::bootstrap)) ||
                        ((scenario == 3u) && (value.kind == EQueryKind::devices)))
                    {
                        value.status = EQueryStatus::failed;
                        if (value.has_result) value.result = VK_ERROR_INITIALIZATION_FAILED;
                    }
                }
            }
            if (scenario == 4u)
            {
                for (std::size_t i = 0u; i < facts.queries.size(); ++i)
                {
                    if (facts.queries[i].kind == EQueryKind::bootstrap)
                    {
                        facts.queries[i].kind = EQueryKind::devices;
                        facts.queries[i].path = EQueryPath::legacy;
                    }
                }
            }
            if (scenario == 5u)
            {
                const SAuditQuery duplicate_query = facts.queries[0];
                TEST_EXPECT(test, (duplicate_query.kind == EQueryKind::bootstrap));
                TEST_EXPECT(test, facts.queries.push_back(duplicate_query));
            }
            CBakedDocumentBlock bytes;
            schema::SDataOperationDiagnostic diagnostic;
            TEST_EXPECT(test, compose_baseline(facts, { 71u, side + 1u }, bytes));
            TEST_EXPECT(test, (reports[side].open(bytes.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid));
        }
        SBaselineComparison result;
        compare(test, reports[0], reports[1], result);
        const bool confirmed = (scenario < 2u) || (scenario == 3u);
        TEST_EXPECT(test, (result.complete && result.has_unresolved && (result.has_changes == confirmed) &&
            (result.invalidate_prior_environment == confirmed)));
        bool exact_delta{};
        for (std::size_t i = 0u; i < result.differences.size(); ++i)
        {
            const SBaselineDifference& difference = result.differences[i];
            if (difference.subject != EBaselineSubject::environment) continue;
            exact_delta |= difference.change == ((scenario == 1u) ? EBaselineChange::added : EBaselineChange::removed);
        }
        TEST_EXPECT(test, (exact_delta == confirmed));
    }
}

static bool inactive_display(platform::runtime::SReportCandidate& native) noexcept
{
    using namespace platform_report_v1;
    PlatformQueryResult query = native.queries[6];
    query.id = static_cast<std::uint32_t>(native.queries.size()) + 1u;
    query.subject_id = 2u;
    PlatformDisplay display = native.displays[0];
    display.id = 2u;
    display.active = PlatformTruth::no;
    display.label_query_id = query.id;
    display.identities = { 1, static_cast<std::int32_t>(native.identities.size()), 2u };
    const std::uint32_t first = static_cast<std::uint32_t>(native.bytes.size());
    if (!native.bytes.push_back_zeroed(12u)) return false;
    native.bytes[first].value = 31u;
    native.bytes[first + 8u].value = 1u;
    const std::int32_t path = static_cast<std::int32_t>(native.text.append("native-inactive-display-path"));
    const std::uint32_t identity = static_cast<std::uint32_t>(native.identities.size()) + 1u;
    if ((path <= 0) || !native.identities.push_back({ identity, PlatformNativeIdentityKind::windows_ccd_target, 1u,
            { 1, static_cast<std::int32_t>(first), 12u }, { -1 } }) ||
        !native.identities.push_back({ identity + 1u, PlatformNativeIdentityKind::windows_monitor_device_path, query.id,
            { -1, 0, 0u }, { path } }) || !native.queries.push_back(query) || !native.displays.push_back(display))
    {
        return false;
    }
    ++native.header.native_calls;
    ++native.header.queries.count;
    ++native.header.displays.count;
    platform::reports::identity_permissions(native.identities[identity - 1u]);
    platform::reports::identity_permissions(native.identities[identity]);
    native.header.native_identities.count += 2u;
    return true;
}

static void required_field_cases(tests::TTestContext& test, const unsigned group)
{
    using namespace platform_report_v1;
    const SAccess access = controlled_access();
    CAuditQuery query;
    TEST_EXPECT(test, query.begin(access));
    while (!query.finished()) TEST_EXPECT(test, query.advance(access));
    platform::runtime::SReportCandidate original;
    TEST_EXPECT(test, baseline_platform(original));
    if (group == 8u) TEST_EXPECT(test, inactive_display(original));
    CBakedDocumentBlock bytes;
    CBaselineReport previous;
    schema::SDataOperationDiagnostic diagnostic;
    TEST_EXPECT(test, compose_baseline(query.facts(), { 71u, 1u }, bytes, &original));
    TEST_EXPECT(test, (previous.open(bytes.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid));
    TEST_EXPECT(test, baseline_usability(previous.view()).usable);
    const unsigned counts[]{ 3u, 5u, 7u, 3u, 5u, 8u, 6u };
    for (unsigned scenario = 0u; scenario < counts[group - 3u]; ++scenario)
    {
        std::printf("Baseline required fields group %u scenario %u\n", group, scenario);
        platform::runtime::SReportCandidate native;
        TEST_EXPECT(test, baseline_platform(native));
        if (group == 8u) TEST_EXPECT(test, inactive_display(native));
        PlatformDesktopState& desktop = native.sources[0].desktop;
        PlatformDesktopState& gdi = native.sources[0].current_settings;
        PlatformSignalState& signal = native.paths[0].signal;
        PlatformDesktopImageState& image = native.paths[0].desktop_image;
        PlatformDisplayModeValue& mode = native.modes[0];
        if (group == 3u)
        {
            constexpr std::uint32_t bits[]{ PlatformDesktopFields::rectangle, PlatformDesktopFields::format, PlatformDesktopFields::depth };
            desktop.known_fields &= ~bits[scenario];
            if (!scenario) desktop.rectangle = {};
            else if (scenario == 1u) desktop.format = {};
            else desktop.bits_per_pixel = 0u;
        }
        else if (group == 4u)
        {
            constexpr std::uint32_t bits[]{ PlatformDesktopFields::rectangle, PlatformDesktopFields::depth,
                PlatformDesktopFields::refresh, PlatformDesktopFields::rotation, PlatformDesktopFields::scaling };
            gdi.known_fields &= ~bits[scenario];
            if (!scenario) gdi.rectangle = {};
            else if (scenario == 1u) gdi.bits_per_pixel = 0u;
            else if (scenario == 2u) gdi.refresh = {};
            else if (scenario == 3u) gdi.rotation = {};
            else gdi.scaling = {};
        }
        else if (group == 5u)
        {
            constexpr std::uint32_t bits[]{ PlatformSignalFields::extent, PlatformSignalFields::reported_refresh,
                PlatformSignalFields::physical_refresh, PlatformSignalFields::scan, PlatformSignalFields::rotation,
                PlatformSignalFields::scaling, PlatformSignalFields::virtual_refresh };
            signal.known_fields &= ~bits[scenario];
            if (!scenario) signal.extent = {};
            else if (scenario == 1u) signal.reported_refresh = {};
            else if (scenario == 2u) signal.physical_refresh = {};
            else if (scenario == 3u) signal.scan = {};
            else if (scenario == 4u) signal.rotation = {};
            else if (scenario == 5u) signal.scaling = {};
            else native.paths[0].native_flags |= 0x10u;
        }
        else if (group == 6u)
        {
            image.known_fields = 7u & ~(1u << scenario);
            // Zero-valued extents/rectangles are typed values, not missing bits.
        }
        else if (group == 7u)
        {
            constexpr std::uint32_t bits[]{ PlatformModeFields::extent, PlatformModeFields::depth,
                PlatformModeFields::refresh, PlatformModeFields::scan, PlatformModeFields::rotation };
            mode.known_fields &= ~bits[scenario];
            if (!scenario) mode.extent = {};
            else if (scenario == 1u) mode.bits_per_pixel = 0u;
            else if (scenario == 2u) mode.refresh = {};
            else if (scenario == 3u) mode.scan = {};
            else mode.rotation = {};
        }
        else if (group == 8u)
        {
            if (!scenario)
            {
                native.displays[1].active = PlatformTruth::unknown;
            }
            else if (scenario == 1u) native.displays[0].available = PlatformTruth::unknown;
            else if (scenario == 2u) native.displays[0].connection = {};
            else if (scenario == 3u) native.sources[0].primary = PlatformTruth::unknown;
            else if (scenario == 4u) native.sources[0].desktop_attached = PlatformTruth::unknown;
            else if (scenario == 5u) gdi.refresh = {};
            else if (scenario == 6u) signal.physical_refresh = {};
            else desktop.format = {};
        }
        else
        {
            if (scenario == 1u)
            {
                desktop.format = { PlatformFormat::other, 9u };
                desktop.known_fields &= ~PlatformDesktopFields::depth;
                desktop.bits_per_pixel = 0u;
            }
            else if (scenario == 2u)
            {
                gdi.refresh = mode.refresh = native.modes[1].refresh = signal.reported_refresh = signal.physical_refresh =
                    { PlatformRefreshPrecision::unspecified, 0u, 0u };
            }
            else if (scenario == 3u)
            {
                native.paths[0].native_flags |= 0x10u;
                signal.known_fields |= PlatformSignalFields::virtual_refresh;
                signal.virtual_refresh = signal.reported_refresh;
            }
            else if (scenario == 4u) image.known_fields = 7u;
            else if (scenario == 5u)
            {
                TEST_EXPECT(test, inactive_display(native));
            }
        }
        desktop.expected_fields = platform::reports::windows::desktop_expected(desktop.format.native_code);
        signal.applicable_fields = signal.expected_fields =
            platform::reports::windows::signal_expected(native.queries[0].native_flags, native.paths[0].native_flags);
        if ((group == 6u) || ((group == 9u) && (scenario == 4u)))
        {
            native.paths[0].image_supplied = PlatformTruth::yes;
            image.applicable_fields = image.expected_fields = 7u;
        }
        bytes = {};
        CBaselineReport candidate;
        TEST_EXPECT(test, compose_baseline(query.facts(), { 72u, scenario + 1u }, bytes, &native));
        TEST_EXPECT(test, (candidate.open(bytes.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid));
        if (!candidate.view().is_ready()) continue;
        const bool usable = group == 9u;
        TEST_EXPECT(test, (baseline_usability(candidate.view()).usable == usable));
        SBaselineComparison equal;
        compare(test, candidate, candidate, equal);
        TEST_EXPECT(test, (equal.complete && !equal.has_changes && (equal.has_unresolved == !usable)));
        if (usable) continue;
        SBaselineComparison changed;
        compare(test, previous, candidate, changed);
        bool coverage{};
        for (std::size_t i = 0u; i < changed.differences.size(); ++i)
        {
            coverage |= changed.differences[i].change == EBaselineChange::coverage;
        }
        TEST_EXPECT(test, (changed.complete && changed.has_unresolved && !changed.invalidate_prior_environment));
        // Introducing a required virtual field or a partial formerly-absent image
        // can add uncertainty without losing an already-known value.
        if ((group != 6u) && !((group == 5u) && (scenario == 6u)))
        {
            TEST_EXPECT(test, (changed.has_changes && coverage));
        }
    }
}

void baseline_required_cases(tests::TTestContext& test, const unsigned group)
{
    if (group >= 3u)
    {
        required_field_cases(test, group);
        return;
    }
    const SAccess access = controlled_access();
    CAuditQuery query;
    TEST_EXPECT(test, query.begin(access));
    while (!query.finished()) TEST_EXPECT(test, query.advance(access));
    platform::runtime::SReportCandidate native;
    TEST_EXPECT(test, baseline_platform(native, group ? 5u : 0u));
    if (!group)
    {
        native.sources[0].current_settings = {};
        native.sources[0].current_settings.applicable_fields =
            native.sources[0].current_settings.expected_fields = platform::reports::windows::settings_fields;
        native.sources[0].current_settings.query_id = 11u;
        native.sources[0].current_settings.known_fields = platform_report_v1::PlatformDesktopFields::depth;
        native.sources[0].current_settings.bits_per_pixel = 32u;
    }
    if (group == 1u)
    {
        native.queries[7].error_domain = platform_report_v1::PlatformErrorDomain::none;
        native.queries[7].native_error = 0u;
    }
    if (group == 2u) native.queries[7].native_error = 0x80070005u;
    CBakedDocumentBlock bytes;
    CBaselineReport report;
    schema::SDataOperationDiagnostic diagnostic;
    TEST_EXPECT(test, compose_baseline(query.facts(), { 71u, 1u }, bytes, &native));
    TEST_EXPECT(test, (report.open(bytes.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid));
    TEST_EXPECT(test, !baseline_usability(report.view()).usable);
    if (!group)
    {
        SBaselineComparison result;
        compare(test, report, report, result);
        TEST_EXPECT(test, (result.complete && result.has_unresolved && !result.has_changes));
        platform::runtime::SReportCandidate complete;
        TEST_EXPECT(test, baseline_platform(complete));
        CBaselineReport previous;
        bytes = {};
        TEST_EXPECT(test, compose_baseline(query.facts(), { 72u, 1u }, bytes, &complete));
        TEST_EXPECT(test, (previous.open(bytes.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid));
        query.facts().devices[0].properties.driverVersion = 23u;
        CBaselineReport replacement;
        bytes = {};
        TEST_EXPECT(test, compose_baseline(query.facts(), { 72u, 2u }, bytes, &native));
        TEST_EXPECT(test, (replacement.open(bytes.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid));
        compare(test, previous, replacement, result);
        TEST_EXPECT(test, (result.complete && result.has_unresolved && result.has_changes && result.invalidate_prior_environment));
    }
}

void baseline_provenance_cases(tests::TTestContext& test, const unsigned group)
{
    using namespace platform_report_v1;
    const SAccess access = controlled_access();
    CAuditQuery query;
    TEST_EXPECT(test, query.begin(access));
    while (!query.finished()) TEST_EXPECT(test, query.advance(access));
    constexpr unsigned indices[]{ 4u, 5u, 6u, 2u, 7u, 8u };
    for (unsigned scenario = 0u; scenario < 6u; ++scenario)
    {
        std::printf("Baseline provenance kind %u scenario %u\n", group, scenario);
        platform::runtime::SReportCandidate native;
        TEST_EXPECT(test, baseline_platform(native, ((scenario == 5u) ? 0u : (group + 1u)), (scenario == 4u)));
        PlatformQueryResult& value = native.queries[indices[group]];
        if (scenario == 1u)
        {
            value.error_domain = PlatformErrorDomain::none;
            value.native_error = 0u;
        }
        else if (scenario == 2u) value.native_error = (group < 4u) ? 5u : 0x80070005u;
        else if (scenario == 3u)
        {
            value.error_domain = (group < 4u) ? PlatformErrorDomain::hresult : PlatformErrorDomain::win32;
            value.native_error = (group < 4u) ? 0x887a0004u : 50u;
        }
        CBakedDocumentBlock bytes;
        CBaselineReport report;
        schema::SDataOperationDiagnostic diagnostic;
        TEST_EXPECT(test, compose_baseline(query.facts(), { 71u, scenario + 1u }, bytes, &native));
        TEST_EXPECT(test, (report.open(bytes.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid));
        const bool usable = (scenario >= 4u) || (!scenario && (group >= 4u));
        TEST_EXPECT(test, (baseline_usability(report.view()).usable == usable));
        SBaselineComparison comparison;
        compare(test, report, report, comparison);
        TEST_EXPECT(test, (comparison.complete && !comparison.has_changes && (usable || comparison.has_unresolved)));
    }
}

void baseline_file_cases(tests::TTestContext& test)
{
    // Native file operations over a controlled valid combined report. This does
    // not claim native display/Vulkan discovery on the non-Windows backend.
    const std::string path = test_environment::test_output_path("baseline-native-file.bsd");
    const SAccess access = controlled_access();
    CAuditQuery query;
    TEST_EXPECT(test, query.begin(access));
    while (!query.finished()) TEST_EXPECT(test, query.advance(access));
    platform::runtime::SReportCandidate native;
    TEST_EXPECT(test, baseline_platform(native));
    CBaselineReport previous;
    for (unsigned replacement = 0u; replacement < 2u; ++replacement)
    {
        query.facts().devices[0].properties.driverVersion += replacement;
        CBakedDocumentBlock authored;
        TEST_EXPECT(test, compose_baseline(query.facts(), { 71u, replacement + 1u }, authored, &native));
        platform::filesystem::SFileSaveDiagnostic save;
        TEST_EXPECT(test, platform::filesystem::saveFile(path.c_str(), authored.buffer_bytes().const_view(), &save));
        TEST_EXPECT(test, ((save.primary.operation == platform::filesystem::EFileSaveOperation::none) &&
            (save.cleanup.operation == platform::filesystem::EFileSaveOperation::none)));
        CByteBuffer loaded;
        const platform::filesystem::SFileReadResult read = platform::filesystem::loadFileDetailed(path.c_str(), loaded, (16u << 20u), 0u, 128u);
        TEST_EXPECT(test, (read.outcome == platform::filesystem::EFileReadOutcome::success));
        TEST_EXPECT(test, ((loaded.size() == authored.buffer_bytes().size()) &&
            (std::memcmp(loaded.data(), authored.buffer_bytes().data(), loaded.size()) == 0)));
        CBaselineReport checked;
        schema::SDataOperationDiagnostic diagnostic;
        TEST_EXPECT(test, (checked.open(loaded.const_view(), diagnostic) == EBaselineValidation::valid));
        loaded = {};
        TEST_EXPECT(test, (baseline_usability(checked.view()).usable && (checked.provenance().capture == (replacement + 1u))));
        if (replacement)
        {
            SBaselineComparison result;
            compare(test, previous, checked, result);
            TEST_EXPECT(test, (result.complete && result.has_changes && result.invalidate_prior_environment && !result.has_unresolved));
        }
        else
        {
            TEST_EXPECT(test, (previous.open(authored.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid));
        }
    }
    std::printf("Baseline controlled report native file replacement: %s\n", path.c_str());
}

static void clear_platform_topology(platform::runtime::SReportCandidate& native, const schema::SSpanReference empty)
{
    native.adapters = {};
    native.sources = {};
    native.displays = {};
    native.paths = {};
    native.catalogues = {};
    native.modes = {};
    native.identities = {};
    native.bytes = {};
    native.header.adapters = native.header.sources = native.header.displays = native.header.paths =
        native.header.mode_catalogues = empty;
    native.header.native_identities = {};
}

void baseline_usability_cases(tests::TTestContext& test, const unsigned group)
{
    using namespace platform_report_v1;
    const SAccess access = controlled_access();
    CAuditQuery query;
    TEST_EXPECT(test, query.begin(access));
    while (!query.finished()) TEST_EXPECT(test, query.advance(access));
    const unsigned first = group << 2u;
    for (unsigned scenario = first; scenario < (first + 4u); ++scenario)
    {
        std::printf("Baseline usability veto/root scenario %u\n", scenario);
        platform::runtime::SReportCandidate native;
        TEST_EXPECT(test, baseline_platform(native, (scenario < 3u) ? 5u : 0u));
        native.header.coverage = PlatformCoverage::limited;
        if (scenario < 3u)
        {
            PlatformQueryResult& q = native.queries[7];
            q.reason = PlatformQueryReason::native_failure;
            if (scenario == 1u) q.status = PlatformQueryStatus::failed;
            if (scenario == 2u)
            {
                q.status = PlatformQueryStatus::blocked;
                q.reason = PlatformQueryReason::dependency_missing;
                q.blocked_by_query_id = 1u;
                q.error_domain = PlatformErrorDomain::none;
                q.native_error = q.call_count = q.attempts = 0u;
                --native.header.native_calls;
            }
        }
        else if ((scenario == 3u) || (scenario == 4u))
        {
            PlatformQueryResult& q = native.queries[(scenario == 3u) ? 3u : 10u];
            q.status = PlatformQueryStatus::unsupported;
            q.reason = PlatformQueryReason::api_not_supported;
            q.error_domain = PlatformErrorDomain::win32;
            q.native_error = 50u;
            q.returned_count = 0u;
            if (scenario == 4u)
            {
                native.sources[0].current_settings = {};
                native.sources[0].current_settings.applicable_fields =
                    native.sources[0].current_settings.expected_fields = platform::reports::windows::settings_fields;
                native.sources[0].current_settings.query_id = q.id;
            }
        }
        else if (scenario >= 6u)
        {
            // Canonical whole-backend unsupported needs an actual report and
            // dependency proof. An unrelated not-applicable check is inadequate.
            clear_platform_topology(native, { -1, 0, 0u });
            native.header.discovery = PlatformDiscovery::unsupported;
            native.header.queries.count = 2u;
            native.header.native_calls = 1u;
            TEST_EXPECT(test, native.queries.resize(2u));
            PlatformQueryResult& root = native.queries[0];
            root.status = PlatformQueryStatus::unsupported;
            root.reason = PlatformQueryReason::api_not_supported;
            root.error_domain = PlatformErrorDomain::win32;
            root.native_error = 50u;
            root.returned_count = 0u;
            PlatformQueryResult& check = native.queries[1];
            check.status = (scenario == 6u) ? PlatformQueryStatus::blocked : PlatformQueryStatus::not_applicable;
            check.reason = (scenario == 6u) ? PlatformQueryReason::dependency_missing : PlatformQueryReason::none;
            check.blocked_by_query_id = (scenario == 6u) ? 1u : 0u;
            check.call_count = check.attempts = check.returned_count = check.native_flags = 0u;
        }
        CBakedDocumentBlock bytes;
        const bool composed = compose_baseline(query.facts(), { 71u, 1u }, bytes, &native);
        TEST_EXPECT(test, composed);
        if (!composed) continue;
        CBaselineReport checked;
        schema::SDataOperationDiagnostic diagnostic;
        TEST_EXPECT(test, (checked.open(bytes.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid));
        const SBaselineUsability usable = baseline_usability(checked.view());
        TEST_EXPECT(test, (usable.usable == (scenario == 6u)));
        if (scenario >= 6u) TEST_EXPECT(test, !usable.topology_known);
    }
}

void baseline_gpu_cases(tests::TTestContext& test, const unsigned group)
{
    const SAccess access = controlled_access();
    platform::runtime::SReportCandidate native;
    TEST_EXPECT(test, baseline_platform(native));
    CBaselineReport previous;
    schema::SDataOperationDiagnostic diagnostic;
    {
        CAuditQuery query;
        TEST_EXPECT(test, query.begin(access));
        while (!query.finished()) TEST_EXPECT(test, query.advance(access));
        TEST_EXPECT(test, multiset_facts(query.facts()));
        CBakedDocumentBlock bytes;
        TEST_EXPECT(test, compose_baseline(query.facts(), { 71u, 1u }, bytes, &native));
        TEST_EXPECT(test, (previous.open(bytes.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid));
    }
    const unsigned first = group << 2u;
    for (unsigned scenario = first; scenario < (first + 4u); ++scenario)
    {
        std::printf("Baseline Vulkan multiset scenario %u\n", scenario);
        CAuditQuery query;
        TEST_EXPECT(test, query.begin(access));
        while (!query.finished()) TEST_EXPECT(test, query.advance(access));
        SAuditFacts& facts = query.facts();
        TEST_EXPECT(test, multiset_facts(facts));
        SAuditDevice& device = facts.devices[0];
        switch (scenario)
        {
            case 0u:
            {
                std::swap(facts.queues[0].value, facts.queues[1].value);
                std::swap(device.memory.memoryHeaps[0], device.memory.memoryHeaps[1]);
                for (VkMemoryType& type : device.memory.memoryTypes) type.heapIndex ^= 1u;
                std::reverse(device.memory.memoryTypes, (device.memory.memoryTypes + VK_MAX_MEMORY_TYPES));
                std::reverse(facts.extensions.data() + device.extension_first,
                    facts.extensions.data() + device.extension_first + device.extension_count);
                std::reverse(facts.queries.data(), facts.queries.data() + facts.queries.size());
                break;
            }
            case 1u:
            {
                facts.queues[1].value = facts.queues[0].value;
                break;
            }
            case 2u:
            {
                device.memory.memoryTypes[1].propertyFlags |= VK_MEMORY_PROPERTY_HOST_CACHED_BIT;
                break;
            }
            case 3u:
            {
                device.memory.memoryTypes[1].heapIndex = 0u;
                break;
            }
            case 4u:
            {
                device.memory.memoryHeaps[1].size <<= 1u;
                break;
            }
            case 5u:
            {
                device.features.geometryShader = !device.features.geometryShader;
                break;
            }
            case 6u:
            {
                device.properties.limits.minTexelOffset = -7;
                device.properties.limits.pointSizeRange[1] = 3.75f;
                break;
            }
            case 7u:
            {
                facts.formats[0].value.optimalTilingFeatures ^= VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT;
                break;
            }
            case 8u:
            {
                std::memcpy(device.properties.deviceName, "Renamed device", sizeof("Renamed device"));
                break;
            }
            case 9u:
            {
                device.identity.driverUUID[0] ^= 1u;
                break;
            }
            case 10u:
            {
                ++facts.extensions[device.extension_first].value.specVersion;
                break;
            }
            case 11u:
            {
                std::memset(device.identity.deviceUUID, 0, sizeof(device.identity.deviceUUID));
                break;
            }
        }
        CBakedDocumentBlock bytes;
        TEST_EXPECT(test, compose_baseline(facts, { 92u, 37u }, bytes, &native));
        CBaselineReport fresh;
        TEST_EXPECT(test, (fresh.open(bytes.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid));
        SBaselineComparison result;
        compare(test, previous, fresh, result);
        TEST_EXPECT(test, result.complete);
        if (scenario == 11u)
        {
            TEST_EXPECT(test, (result.has_unresolved && !result.invalidate_prior_environment));
        }
        else
        {
            TEST_EXPECT(test, (!result.has_unresolved && (result.has_changes == (scenario != 0u))));
            TEST_EXPECT(test, (result.invalidate_prior_environment == ((scenario != 0u) && (scenario != 7u) && (scenario != 8u))));
        }
        if (scenario == 7u)
        {
            bool attachment{};
            for (std::size_t i = 0u; i < result.impacts.size(); ++i)
            {
                attachment |= result.impacts[i].reason == EBaselineImpact::attachment_format;
            }
            TEST_EXPECT(test, attachment);
        }
    }
}

static void baseline_bounds_comparison(tests::TTestContext& test, const CBaselineReport& previous,
    const CBaselineReport& fresh, const unsigned group)
{
    std::printf("Baseline bounds comparison begun group %u\n", group);
    std::fflush(stdout);
    SBaselineComparison result;
    if (!group)
    {
        compare(test, previous, fresh, result);
        TEST_EXPECT(test, (result.complete && !result.has_changes && !result.has_unresolved));
        TEST_EXPECT(test, (result.work_used < schema::SDataOperationLimits{}.work_credits));
        return;
    }
    CBaselineComparison comparison;
    TEST_EXPECT(test, comparison.begin(&previous, fresh));
    unsigned steps{};
    while (!comparison.finished() && (steps < 100000u))
    {
        ++steps;
        (void)comparison.advance();
    }
    TEST_EXPECT(test, (comparison.take_result(result) && result.complete && result.has_changes && result.invalidate_prior_environment));
    std::printf("Baseline large-mode comparison steps %u work %llu peak %llu differences %zu reason %u limit %u\n", steps,
        static_cast<unsigned long long>(result.work_used), static_cast<unsigned long long>(result.peak_storage), result.differences.size(),
        static_cast<unsigned>(result.diagnostic.reason), static_cast<unsigned>(result.diagnostic.limit));
    TEST_EXPECT(test, (result.differences.size() == 2049u));
    if (group == 1u)
    {
        SBaselineComparison cancelled;
        compare(test, previous, fresh, cancelled, {}, steps - 2u);
        TEST_EXPECT(test, (!cancelled.complete && cancelled.has_unresolved && cancelled.has_changes && cancelled.invalidate_prior_environment));
        return;
    }
    const unsigned first_limit = (group >= 3u) ? (group - 3u) : 0u;
    const unsigned end_limit = (group >= 3u) ? (first_limit + 1u) : 4u;
    for (unsigned scenario = first_limit; scenario < end_limit; ++scenario)
    {
        schema::SDataOperationLimits limits;
        if (scenario == 0u) limits.owned_bytes = result.peak_storage >> 1u;
        if (scenario == 1u) limits.result_bytes = 1024u;
        if (scenario == 2u) limits.work_credits = result.work_used - 100u;
        if (scenario == 3u) limits.records = 4096u;
        std::printf("Baseline injected limit %u owned %llu result %llu work %llu records %llu\n", scenario,
            static_cast<unsigned long long>(limits.owned_bytes), static_cast<unsigned long long>(limits.result_bytes),
            static_cast<unsigned long long>(limits.work_credits), static_cast<unsigned long long>(limits.records));
        SBaselineComparison limited;
        compare(test, previous, fresh, limited, limits);
        TEST_EXPECT(test, (!limited.complete && limited.has_unresolved &&
            (limited.diagnostic.reason == schema::EDataOperationReason::limit_exceeded)));
        if ((scenario == 1u) || (scenario == 2u))
        {
            TEST_EXPECT(test, (limited.has_changes && limited.invalidate_prior_environment));
        }
    }
}

void baseline_mask_cases(tests::TTestContext& test, const unsigned group)
{
    using namespace platform_report_v1;
    const SAccess access = controlled_access();
    CAuditQuery query;
    TEST_EXPECT(test, query.begin(access));
    while (!query.finished()) TEST_EXPECT(test, query.advance(access));
    for (unsigned scenario = (group << 1u); scenario < std::min(((group + 1u) << 1u), 7u); ++scenario)
    {
        std::printf("Baseline mask histogram scenario %u\n", scenario);
        platform::runtime::SReportCandidate native;
        TEST_EXPECT(test, baseline_platform(native));
        const PlatformDisplayModeValue gdi = native.modes[0], dxgi = native.modes[1];
        TEST_EXPECT(test, native.modes.resize(5u));
        for (unsigned i = 0u; i < 4u; ++i)
        {
            native.modes[i] = gdi;
            native.modes[i].extent.width += i;
            if (i >= 2u)
            {
                native.modes[i].known_fields |= PlatformModeFields::scaling;
                native.modes[i].scaling = { PlatformScaling::preferred, 0u };
            }
        }
        native.modes[4] = dxgi;
        native.catalogues[0].modes.count = 4u;
        native.catalogues[1].modes.first = 4;
        native.queries[11].returned_count = 4u;
        if (scenario == 5u)
        {
            for (unsigned i = 0u; i < 2u; ++i)
            {
                native.modes[i].known_fields &= ~PlatformModeFields::depth;
                native.modes[i].bits_per_pixel = 0u;
            }
        }
        if (scenario == 6u) native.modes[1] = native.modes[0];
        const auto sort_modes = [&]()
        {
            std::sort(native.modes.data(), (native.modes.data() + 4u),
                [](const PlatformDisplayModeValue& a, const PlatformDisplayModeValue& b)
                {
                    return platform::reports::compare_modes(a, b) < 0;
                });
        };
        sort_modes();
        CBakedDocumentBlock bytes;
        query.facts().devices[0].properties.driverVersion = 7u;
        const bool composed = compose_baseline(query.facts(), { 71u, 1u }, bytes, &native);
        if (scenario == 6u)
        {
            // Exact duplicate tuples are prohibited by current canonical input
            // validation. Repeated masks on distinct tuples remain legitimate.
            TEST_EXPECT(test, !composed);
            continue;
        }
        TEST_EXPECT(test, composed);
        CBaselineReport previous, fresh;
        schema::SDataOperationDiagnostic diagnostic;
        TEST_EXPECT(test, (previous.open(bytes.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid));
        bytes = {};
        TEST_EXPECT(test, (baseline_usability(previous.view()).usable == (scenario != 5u)));
        SBaselineComparison identical;
        compare(test, previous, previous, identical);
        TEST_EXPECT(test, (identical.complete && !identical.has_changes && (identical.has_unresolved == (scenario == 5u))));
        if (scenario == 1u)
        {
            // Preserve the histogram, but associate its two masks with different
            // extents. Histogram equality must not hide the tuple changes.
            std::swap(native.modes[1].known_fields, native.modes[2].known_fields);
            std::swap(native.modes[1].scaling, native.modes[2].scaling);
        }
        else if ((scenario == 2u) || (scenario == 5u)) ++native.modes[3].extent.height;
        else if (scenario == 3u)
        {
            native.modes[2].known_fields &= ~PlatformModeFields::scaling;
            native.modes[2].scaling = {};
        }
        else if (scenario == 4u)
        {
            native.modes[0].known_fields &= ~PlatformModeFields::depth;
            native.modes[0].bits_per_pixel = 0u;
        }
        if (scenario >= 4u) ++query.facts().devices[0].properties.driverVersion;
        sort_modes();
        if (!scenario)
        {
            std::rotate(native.modes.data(), (native.modes.data() + 4u), (native.modes.data() + 5u));
            native.catalogues[0].modes.first = 1;
            native.catalogues[1].modes.first = 0;
            std::swap(native.catalogues[0], native.catalogues[1]);
        }
        TEST_EXPECT(test, compose_baseline(query.facts(), { 92u, 7u }, bytes, &native));
        TEST_EXPECT(test, (fresh.open(bytes.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid));
        TEST_EXPECT(test, (baseline_usability(fresh.view()).usable == (scenario < 4u)));
        SBaselineComparison result;
        compare(test, previous, fresh, result);
        TEST_EXPECT(test, (result.complete && (result.has_changes == (scenario != 0u)) &&
            (result.has_unresolved == (scenario >= 4u)) && (result.invalidate_prior_environment == (scenario >= 4u))));
        bool coverage{}, tuples{};
        for (std::size_t i = 0u; i < result.differences.size(); ++i)
        {
            const SBaselineDifference& difference = result.differences[i];
            if (difference.subject != EBaselineSubject::catalogue) continue;
            coverage |= difference.change == EBaselineChange::coverage;
            tuples |= (difference.change == EBaselineChange::added) || (difference.change == EBaselineChange::removed);
        }
        TEST_EXPECT(test, (coverage == ((scenario == 3u) || (scenario == 4u))));
        if ((scenario == 1u) || (scenario == 2u)) TEST_EXPECT(test, tuples);
    }
}

void baseline_bounds_cases(tests::TTestContext& test, const unsigned group)
{
    const SAccess access = controlled_access();
    CAuditQuery query;
    TEST_EXPECT(test, query.begin(access));
    while (!query.finished()) TEST_EXPECT(test, query.advance(access));
    platform::runtime::SReportCandidate native;
    TEST_EXPECT(test, baseline_platform(native));
    constexpr std::uint32_t count = 1024u;
    std::printf("Baseline bounded-mode fixture rows %u pointer_bits %zu\n", count, (sizeof(void*) << 3u));
    std::fflush(stdout);
    const platform_report_v1::PlatformDisplayModeValue gdi = native.modes[0], dxgi = native.modes[1];
    TEST_EXPECT(test, native.modes.resize(count + 1u));
    for (std::uint32_t i = 0u; i < count; ++i)
    {
        native.modes[i] = gdi;
        native.modes[i].extent.width += i;
    }
    native.modes[count] = dxgi;
    std::sort(native.modes.data(), (native.modes.data() + count),
        [](const platform_report_v1::PlatformDisplayModeValue& a, const platform_report_v1::PlatformDisplayModeValue& b)
        {
            return platform::reports::compare_modes(a, b) < 0;
        });
    native.catalogues[0].modes.count = count;
    native.catalogues[1].modes.first = count;
    native.queries[11].returned_count = count;
    CBakedDocumentBlock bytes;
    schema::SDataOperationDiagnostic diagnostic;
    CBaselineReport previous, fresh;
    TEST_EXPECT(test, compose_baseline(query.facts(), { 71u, 1u }, bytes, &native));
    TEST_EXPECT(test, (previous.open(bytes.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid));
    if (!previous.view().is_ready()) return;
    bytes = {};
    if (group)
    {
        ++query.facts().devices[0].properties.driverVersion;
        for (std::uint32_t i = 0u; i < count; ++i) native.modes[i].extent.height += 1u;
    }
    else
    {
        // Canonical lists stay sorted. Their physical placement and catalogue
        // enumeration can change independently of their logical values.
        std::rotate(native.modes.data(), (native.modes.data() + count), (native.modes.data() + count + 1u));
        native.catalogues[0].modes.first = 1;
        native.catalogues[1].modes.first = 0;
        std::swap(native.catalogues[0], native.catalogues[1]);
    }
    TEST_EXPECT(test, compose_baseline(query.facts(), { 92u, 37u }, bytes, &native));
    TEST_EXPECT(test, (fresh.open(bytes.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid));
    if (!fresh.view().is_ready()) return;
    const std::string previous_path = test_environment::test_output_path("baseline-bounds-previous.bsd");
    const std::string fresh_path = test_environment::test_output_path("baseline-bounds-current.bsd");
    TEST_EXPECT(test, platform::filesystem::saveFile(previous_path.c_str(), previous.view().file_bytes()));
    TEST_EXPECT(test, platform::filesystem::saveFile(fresh_path.c_str(), fresh.view().file_bytes()));
    for (const CBaselineReport* const report : { &previous, &fresh })
    {
        const schema::CDataBlockView& view = report->view();
        schema::SDataEntryInfo modes;
        TEST_EXPECT(test, (view.entry(view.find_collection(CStringView{ "PlatformDisplayModeValue" }, CStringView{ "mode_values" }), modes) &&
            (modes.count == (count + 1u))));
        std::printf("Baseline bounds authored and independently validated modes %u bytes %zu\n", modes.count, view.file_bytes().size());
    }
    std::fflush(stdout);
    baseline_bounds_comparison(test, previous, fresh, group);
}

void baseline_bounds_loaded_cases(tests::TTestContext& test, const unsigned group)
{
#if defined(_WIN32)
    char stored_paths[2][4096]{};
    const char* const names[]{ "MORPHIC_BASELINE_PREVIOUS_INPUT", "MORPHIC_BASELINE_CURRENT_INPUT" };
    for (unsigned i = 0u; i < 2u; ++i)
    {
        std::size_t length{};
        const bool read = (getenv_s(&length, stored_paths[i], sizeof(stored_paths[i]), names[i]) == 0) &&
            (length > 1u) && (length <= sizeof(stored_paths[i]));
        TEST_EXPECT(test, read);
        if (!read) return;
    }
    const char* const paths[]{ stored_paths[0], stored_paths[1] };
#else
    const char* const paths[]{ std::getenv("MORPHIC_BASELINE_PREVIOUS_INPUT"), std::getenv("MORPHIC_BASELINE_CURRENT_INPUT") };
#endif
    CBaselineReport reports[2];
    for (unsigned i = 0u; i < 2u; ++i)
    {
        TEST_EXPECT(test, (paths[i] != nullptr));
        if (!paths[i]) return;
        CByteBuffer loaded;
        const platform::filesystem::SFileReadResult read = platform::filesystem::loadFileDetailed(paths[i], loaded, (16u << 20u), 0u, 128u);
        TEST_EXPECT(test, (read.outcome == platform::filesystem::EFileReadOutcome::success));
        TEST_EXPECT(test, ((reinterpret_cast<std::uintptr_t>(loaded.data()) & 127u) == 0u));
        schema::SDataOperationDiagnostic diagnostic;
        const EBaselineValidation validated = reports[i].open(loaded.const_view(), diagnostic);
        TEST_EXPECT(test, (validated == EBaselineValidation::valid));
        if (validated != EBaselineValidation::valid)
        {
            return;
        }
        std::memset(loaded.data(), 0xdd, loaded.size());
        loaded = {};
        const schema::CDataBlockView& view = reports[i].view();
        schema::SDataEntryInfo modes;
        TEST_EXPECT(test, view.entry(view.find_collection(CStringView{ "PlatformDisplayModeValue" }, CStringView{ "mode_values" }), modes));
        TEST_EXPECT(test, (modes.count == 1025u));
        TEST_EXPECT(test, baseline_usability(view).usable);
        std::printf("Baseline replay report %u owned and strictly validated modes %u pointer_bits %zu\n", i, modes.count, (sizeof(void*) << 3u));
        std::fflush(stdout);
        if (modes.count != 1025u) return;
    }
    baseline_bounds_comparison(test, reports[0], reports[1], group);
}

template<class T>
static bool mutate_field(const schema::CDataBlockView& view, const char* const type, const char* const name,
    const bool instance, const std::initializer_list<const char*> path, const T value) noexcept
{
    schema::CDataValueView row;
    const schema::CDataEntryHandle entry = instance ? view.find_instance(CStringView{ type }, CStringView{ name }) :
        view.find_collection(CStringView{ type }, CStringView{ name });
    if (!view.value(entry, 0u, row)) return false;
    for (const char* const component : path)
    {
        schema::CDataValueView next;
        if (!view.member(row, CStringView{ component }, next))
        {
            return false;
        }
        row = next;
    }
    CByteConstView bytes;
    if (!view.bytes(row, bytes) || (bytes.size() != sizeof(T)))
    {
        return false;
    }
    std::memcpy(const_cast<std::uint8_t*>(bytes.data()), &value, sizeof(T));
    return true;
}

static bool add_provider(platform::runtime::SReportCandidate& candidate) noexcept
{
    using namespace platform_report_v1;
    using Q = PlatformQueryKind;
    using I = PlatformNativeIdentityKind;
    PlatformReportHeader& header = candidate.header;
    PlatformAdapter adapter{};
    adapter.id = ++header.adapters.count;
    ++candidate.queries[header.provider_query_id - 1u].returned_count;
    adapter.discovery_query_id = header.provider_query_id;
    adapter.identities = { 1, static_cast<std::int32_t>(header.native_identities.count), 4u };
    adapter.label_query_id = header.queries.count + 1u;
    for (const PlatformQueryApi api : { PlatformQueryApi::x11_randr, PlatformQueryApi::x11_dri3, PlatformQueryApi::linux_sysfs })
    {
        PlatformQueryResult query{};
        query.id = ++header.queries.count;
        query.kind = (api == PlatformQueryApi::x11_randr) ? Q::adapter_description : Q::device_identity;
        query.api = api;
        query.subject_kind = PlatformSubjectKind::adapter;
        query.subject_id = adapter.id;
        query.attempts = query.call_count = 1u;
        query.status = PlatformQueryStatus::success;
        query.diagnostic = { -1 };
        query.returned_count = (api == PlatformQueryApi::linux_sysfs) ? 3u : 1u;
        ++header.native_calls;
        if (!candidate.queries.push_back(query))
        {
            return false;
        }
    }
    for (const I kind : { I::randr_provider, I::drm_primary, I::drm_render, I::pci_address })
    {
        PlatformNativeIdentity row{};
        row.id = ++header.native_identities.count;
        row.kind = kind;
        row.bytes = { -1, 0, 0u };
        row.text = { -1 };
        row.query_id = header.queries.count;
        if (kind == I::randr_provider)
        {
            row.query_id = adapter.label_query_id;
            row.address.xid = 500u + adapter.id;
        }
        else if (kind == I::pci_address) row.address = { 0u, 0u, 0u, 1u, 2u, 3u, 4u, 0u };
        else
        {
            row.address.major_number = 226u;
            row.address.minor_number = (kind == I::drm_primary) ? 1u : 128u;
        }
        platform::reports::identity_permissions(row);
        if (!candidate.identities.push_back(row))
        {
            return false;
        }
    }
    header.adapters.collection_id = 1;
    return candidate.adapters.push_back(adapter);
}

static void competing_claims(tests::TTestContext& test, const unsigned group)
{
    // Adapter one is claimed by a consistent device and a conflicting one.
    // The latter's PCI address can independently implicate adapter two.
    const bool split = group != 6u;
    const bool partial = group == 8u;
    for (const bool reversed : { false, true })
    {
        const SAccess access = controlled_addresses(3u, 4u);
        CAuditQuery query;
        TEST_EXPECT(test, query.begin(access));
        while (!query.finished()) TEST_EXPECT(test, query.advance(access));
        SAuditFacts& facts = query.facts();
        TEST_EXPECT(test, (facts.complete && (facts.devices.size() == 4u)));
        if (facts.devices.size() != 4u) return;
        platform::runtime::SReportCandidate native;
        const bool created = randr_platform(native, 0u) && add_provider(native) && add_provider(native) && add_provider(native);
        TEST_EXPECT(test, created);
        if (!created) return;
        for (unsigned i = 1u; i < 3u; ++i)
        {
            const std::size_t start = static_cast<std::size_t>(native.adapters[i].identities.first);
            native.identities[start + 1u].address.minor_number += i;
            native.identities[start + 2u].address.minor_number += i;
            native.identities[start + 3u].address.domain += i;
        }
        const unsigned mixed = reversed ? 0u : 1u;
        facts.devices[mixed].pci.pciDomain = split ? 2u : 90u;
        for (unsigned i = 2u; i < 4u; ++i)
        {
            SAuditDevice& device = facts.devices[i];
            const unsigned offset = (partial && reversed && (i == 3u)) ? 8u : (i - 1u);
            device.drm.primaryMinor += offset;
            device.drm.renderMinor += offset;
            device.pci.pciDomain += offset;
        }
        facts.complete = !partial;
        CBakedDocumentBlock bytes;
        schema::SDataOperationDiagnostic diagnostic;
        CBaselineReport current;
        TEST_EXPECT(test, compose_baseline(facts, { 71u, 1u }, bytes, &native));
        TEST_EXPECT(test, (current.open(bytes.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid));
        TEST_EXPECT(test, (facts.associations.size() == 4u));
        if (!current.ready() || (facts.associations.size() != 4u))
        {
            return;
        }
        for (unsigned i = 0u; i < 4u; ++i)
        {
            const bool conflict = (i < 2u) || (split && (i == 2u));
            const EAssociation expected = conflict ? EAssociation::ambiguous :
                (partial ? EAssociation::unavailable : EAssociation::matched);
            TEST_EXPECT(test, ((facts.associations[i].match == expected) &&
                (facts.associations[i].adapter == ((expected == EAssociation::matched) ? i : 0u))));
        }
        // Forge a unique match for the consistent claimant, or suppress the
        // incomplete inventory marker to claim a known match or absence.
        CBakedDocumentBlock copy;
        schema::CBakedDataBlock owned;
        schema::CDataBlockView view;
        schema::SDataBlockDiagnostic storage;
        CBaselineReport forged;
        TEST_EXPECT(test, (copy_audit_block(current.view().file_bytes(), copy, diagnostic) &&
            owned.adopt_local(std::move(copy), storage) && view.bind(owned, {}, diagnostic)));
        if (partial)
        {
            TEST_EXPECT(test, mutate_field(view, "RenderingAuditHeader", "rendering_audit", true,
                { "inventory_complete" }, std::uint8_t{ 1u }));
        }
        else
        {
            TEST_EXPECT(test, mutate_field(view, "VulkanAuditAssociation", "vulkan_associations", false,
                { "platform_adapter" }, 1u));
            TEST_EXPECT(test, mutate_field(view, "VulkanAuditAssociation", "vulkan_associations", false,
                { "match" }, static_cast<unsigned>(EAssociation::matched)));
        }
        TEST_EXPECT(test, (forged.open(view.file_bytes(), diagnostic) == EBaselineValidation::rejected));
    }
}

static void empty_inventory_cases(tests::TTestContext& test, const bool providers)
{
    using namespace platform_report_v1;
    for (unsigned scenario = 0u; scenario < 4u; ++scenario)
    {
        const bool failed = scenario == 1u;
        const bool stale = scenario == 2u;
        const bool incompatible = scenario == 3u;
        const unsigned address_mask = (providers != incompatible) ? 3u : 0u;
        const SAccess access = controlled_addresses(address_mask, 1u);
        CAuditQuery query;
        TEST_EXPECT(test, query.begin(access));
        while (!query.finished()) TEST_EXPECT(test, query.advance(access));
        platform::runtime::SReportCandidate native;
        PlatformReportHeader& header = native.header;
        if (providers)
        {
            TEST_EXPECT(test, randr_platform(native, 0u));
            if (!header.provider_query_id) return;
        }
        else
        {
            TEST_EXPECT(test, baseline_platform(native));
            clear_platform_topology(native, {});
            header.native_calls = header.queries.count = 4u;
            TEST_EXPECT(test, native.queries.resize(4u));
            if (native.queries.size() != 4u) return;
            for (std::size_t i = 0u; i < native.queries.size(); ++i)
            {
                native.queries[i].returned_count = 0u;
            }
        }
        if (failed)
        {
            header.coverage = PlatformCoverage::limited;
            if (providers) header.adapters = { -1, 0, 0u };
            PlatformQueryResult& row = native.queries[providers ? (header.provider_query_id - 1u) : 3u];
            row.status = PlatformQueryStatus::failed;
            row.reason = PlatformQueryReason::native_failure;
            row.error_domain = providers ? PlatformErrorDomain::x11 : PlatformErrorDomain::hresult;
            row.native_error = 2u;
        }
        SAuditFacts& facts = query.facts();
        CBakedDocumentBlock bytes;
        schema::SDataOperationDiagnostic diagnostic;
        CBaselineReport current;
        TEST_EXPECT(test, compose_baseline(facts, { 71u, (scenario + 1u) }, bytes, &native, stale));
        TEST_EXPECT(test, (current.open(bytes.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid));
        const EAssociation expected = (scenario == 0u) ? EAssociation::absent : EAssociation::unavailable;
        TEST_EXPECT(test, ((facts.associations.size() == 1u) && (facts.associations[0].adapter == 0u) &&
            (facts.associations[0].match == expected)));
    }
}

void association_cases(tests::TTestContext& test, const unsigned group)
{
    if ((group == 2u) || (group == 5u)) empty_inventory_cases(test, (group == 2u));
    if (group >= 6u)
    {
        competing_claims(test, group);
        return;
    }
    using M = EAssociation;
    struct SCase { unsigned mask; M expected; };

    constexpr SCase cases[]{
        { 1u, M::matched }, { 1u, M::matched }, { 2u, M::matched },
        { 3u, M::matched }, { 3u, M::ambiguous }, { 3u, M::ambiguous },
        { 1u, M::absent }, { 2u, M::absent }, { 0u, M::unavailable },
        { 3u, M::unavailable }, { 3u, M::unavailable }, { 3u, M::ambiguous },
        { 0u, M::matched }, { 0u, M::unavailable }, { 0u, M::absent },
        { 3u, M::matched }, { 3u, M::ambiguous }, { 3u, M::matched }
    };
    CBaselineReport previous;
    const unsigned first = group * 3u;
    for (unsigned scenario = first; scenario < (first + 3u); ++scenario)
    {
        std::printf("Combined association scenario %u\n", scenario);
        const SCase& item = cases[scenario];
        const SAccess access = controlled_addresses(item.mask, ((scenario == 11u) ? 2u : 1u));
        CAuditQuery query;
        TEST_EXPECT(test, query.begin(access));
        while (!query.finished()) TEST_EXPECT(test, query.advance(access));
        SAuditFacts& facts = query.facts();
        if (!facts.devices.size())
        {
            TEST_EXPECT(test, false);
            return;
        }
        SAuditDevice& device = facts.devices[0];
        TEST_EXPECT(test, ((device.drm_queried == ((item.mask & 1u) != 0u)) && (device.pci_queried == ((item.mask & 2u) != 0u))));
        if (item.mask)
        {
            TEST_EXPECT(test, (!device.identity.deviceLUIDValid && !device.identity.deviceLUID[0] && !device.identity.deviceNodeMask));
        }
        platform::runtime::SReportCandidate native;
        const bool created = (group == 4u) ? baseline_platform(native) : (randr_platform(native, 0u) && add_provider(native));
        TEST_EXPECT(test, created);
        if (!created) return;
        if (scenario == 0u)
        {
            device.drm.hasRender = VK_FALSE;
            device.drm.renderMajor = device.drm.renderMinor = 0;
        }
        if (scenario == 1u)
        {
            device.drm.hasPrimary = VK_FALSE;
            device.drm.primaryMajor = device.drm.primaryMinor = 0;
        }
        if (scenario == 4u) ++device.pci.pciFunction;
        if (scenario == 5u) TEST_EXPECT(test, add_provider(native));
        if (scenario == 6u)
        {
            ++device.drm.primaryMajor;
            ++device.drm.renderMinor;
        }
        if (scenario == 7u) ++device.pci.pciDomain;
        if (scenario == 9u)
        {
            ++native.queries[native.header.provider_query_id - 1u].returned_count;
            native.header.coverage = platform_report_v1::PlatformCoverage::limited;
        }
        if (scenario == 14u) ++device.identity.deviceLUID[0];
        if (scenario == 16u)
        {
            ++device.drm.primaryMinor;
            ++device.properties.driverVersion;
        }
        if (scenario == 17u)
        {
            ++device.pci.pciDomain;
            ++native.identities[native.identities.size() - 1u].address.domain;
        }
        CBakedDocumentBlock bytes;
        schema::SDataOperationDiagnostic diagnostic;
        CBaselineReport current;
        // Keep both capture intervals independent of the producing OS and build.
        const bool export_fixture = (scenario == 3u) || (scenario == 12u);
        if (export_fixture)
        {
            facts.begin_ns = 10u;
            native.header.capture_begin_ns = 20u;
            native.header.capture_end_ns = 30u;
            facts.end_ns = 40u;
        }
        TEST_EXPECT(test, compose_baseline(facts, { 71u, (scenario + 1u) }, bytes, &native, ((scenario == 10u) || (scenario == 13u))));
        TEST_EXPECT(test, (current.open(bytes.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid));
        if (!current.ready()) return;
        TEST_EXPECT(test, (facts.associations.size() == facts.devices.size()));
        for (std::size_t i = 0u; i < facts.associations.size(); ++i)
        {
            TEST_EXPECT(test, ((facts.associations[i].match == item.expected) &&
                (facts.associations[i].adapter == ((item.expected == M::matched) ? 1u : 0u))));
        }
        if (export_fixture)
        {
            const std::string path = test_environment::test_output_path(
                (scenario == 3u) ? "association-randr.bsd" : "association-windows.bsd");
            TEST_EXPECT(test, platform::filesystem::saveFile(path.c_str(), current.view().file_bytes()));
        }
        if (scenario == 3u)
        {
            const auto reject = [&](const std::initializer_list<const char*> fields, const auto value)
            {
                CBakedDocumentBlock copy;
                schema::CBakedDataBlock owned;
                schema::CDataBlockView view;
                schema::SDataBlockDiagnostic storage;
                CBaselineReport forged;
                TEST_EXPECT(test, (copy_audit_block(current.view().file_bytes(), copy, diagnostic) &&
                    owned.adopt_local(std::move(copy), storage) && view.bind(owned, {}, diagnostic) &&
                    mutate_field(view, "VulkanAuditDevice", "vulkan_devices", false, fields, value)));
                TEST_EXPECT(test, (forged.open(view.file_bytes(), diagnostic) == EBaselineValidation::rejected));
            };
            reject({ "drm_queried" }, std::uint8_t{});
            reject({ "pci_queried" }, std::uint8_t{});
            reject({ "drm", "hasRender" }, std::uint8_t{});
            reject({ "drm", "primaryMajor" }, INT64_C(-1));
            reject({ "drm", "renderMinor" }, INT64_C(129));
            reject({ "drm", "renderMinor" }, INT64_C(1));
            reject({ "pci", "pciFunction" }, 5u);
        }
        if (scenario == 15u)
        {
            TEST_EXPECT(test, (previous.open(bytes.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid));
        }
        if (scenario > 15u)
        {
            SBaselineComparison result;
            compare(test, previous, current, result);
            TEST_EXPECT(test, (result.complete && result.has_unresolved && (result.has_changes == (scenario == 16u))));
        }
    }
}

static constexpr char k_device_type[] = "VulkanAuditDevice";

// Keep expected spellings independent of both production inventories.
static void collection_cases(tests::TTestContext& test, const CBaselineReport& report)
{
    static_assert(sizeof(platform_report_v1::PlatformDisplayModeValue) == 56u);
    const schema::CDataBlockView& view = report.view();
    struct SExpected { const char* type; const char* name; };
    constexpr SExpected expected[]{
        { "PlatformAdapter", "adapters" }, { "PlatformDisplaySource", "sources" },
        { "PlatformDisplay", "displays" }, { "PlatformDisplayPath", "paths" },
        { "PlatformModeCatalogue", "mode_catalogues" }, { "PlatformDisplayModeValue", "mode_values" },
        { "PlatformNativeIdentity", "native_identities" }, { "PlatformByte", "identity_bytes" },
        { "PlatformQueryResult", "queries" },
        { "VulkanAuditDevice", "vulkan_devices" }, { "VulkanAuditPhysicalDeviceProperties", "vulkan_properties" },
        { "VulkanAuditPhysicalDeviceFeatures", "vulkan_features" }, { "VulkanAuditQueueFamilyProperties", "vulkan_queues" },
        { "VulkanAuditMemoryHeap", "vulkan_heaps" }, { "VulkanAuditMemoryType", "vulkan_memory_types" },
        { "VulkanAuditFormat", "vulkan_formats" }, { "VulkanAuditLayer", "vulkan_layers" },
        { "VulkanAuditExtension", "vulkan_extensions" }, { "VulkanAuditQuery", "vulkan_queries" },
        { "VulkanAuditDiagnostic", "vulkan_diagnostics" }, { "VulkanAuditAssociation", "vulkan_associations" }
    };
    TEST_EXPECT(test, (view.entry_count(schema::EDataEntryKind::collection) == std::extent_v<decltype(expected)>));
    for (const SExpected& entry : expected)
    {
        schema::SDataEntryInfo info;
        TEST_EXPECT(test, (view.entry(view.find_collection(CStringView{ entry.type }, CStringView{ entry.name }), info) &&
            info.count && !info.parent));
    }
    schema::CDataValueView adapter, label, identities, identity, payload;
    schema::SDataTextView text;
    schema::SDataRangeView rows, bytes;
    TEST_EXPECT(test, (view.value(view.find_collection(CStringView{ "PlatformAdapter" }, CStringView{ "adapters" }), 0u, adapter) &&
        view.member(adapter, CStringView{ "label" }, label) && view.text(label, text) &&
        (text.stored_text == CStringView{ "Observed label" }) &&
        view.member(adapter, CStringView{ "identities" }, identities) && view.span(identities, rows) && (rows.count == 2u) &&
        view.element(rows, 0u, identity) && view.member(identity, CStringView{ "bytes" }, payload) &&
        view.span(payload, bytes) && (bytes.count == 8u)));
}

static void collection_rejections(tests::TTestContext& test, const CBakedDocument& exported)
{
    enum class EChange { missing, wrong_type, extra, redirected };
    for (const EChange change : { EChange::missing, EChange::wrong_type, EChange::extra, EChange::redirected })
    {
        CLiveDocument document;
        TEST_EXPECT(test, document_translation::promote(exported, document));
        const CNodeKey data = document.object_child(document.root(), CStringView{ "data" });
        const CNodeKey group = document.object_child(data, CStringView{ "VulkanAuditLayer" });
        const CNodeKey layers = document.first_child(group);
        if (change == EChange::redirected)
        {
            CNodeKey target = document.root();
            for (const char* const name : { "instances", "RenderingAuditHeader", "rendering_audit", "declaration", "layers", "collection" })
            {
                target = document.object_child(target, CStringView{ name });
            }
            const CStringView alias{ "redirected" };
            TEST_EXPECT(test, (document.set_name(layers, alias) && document.erase_payload(target) &&
                document.attach_payload(target, document.create_string(alias)).is_valid()));
        }
        else if (change == EChange::extra)
        {
            const CNodeKey extra = document_translation::copy_subtree(document, document, layers, CStringView{ "extra" });
            TEST_EXPECT(test, document.append_child(group, extra).succeeded());
        }
        else
        {
            TEST_EXPECT(test, document.erase(group));
            if (change == EChange::wrong_type)
            {
                const CNodeKey other = document.object_child(data, CStringView{ "VulkanAuditDiagnostic" });
                const CNodeKey wrong = document_translation::copy_subtree(document, document, document.first_child(other),
                    CStringView{ "vulkan_layers" });
                TEST_EXPECT(test, document.append_child(other, wrong).succeeded());
            }
        }
        const schema::SSchemaAssemblyPlan plan{ schema::ESchemaAssembly::existing, schema::ESchemaOutput::runtime_data_block, 1u };
        const schema::SSchemaProcessSource inputs[3]{ { &document } };
        schema::SSchemaProcessingDiagnostic error;
        CBakedDocumentBlock changed;
        const bool baked = schema::process_schema(plan, inputs, {}, changed, error);
        TEST_EXPECT(test, (baked == ((change == EChange::extra) || (change == EChange::redirected))));
        if (!baked) continue;
        CBaselineReport checked;
        schema::SDataOperationDiagnostic diagnostic;
        TEST_EXPECT(test, ((checked.open(changed.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::rejected) &&
            checked.view().is_ready() && (diagnostic.reason == schema::EDataOperationReason::invalid_input)));
    }
}

static void declaration_cases(tests::TTestContext& test, const CBaselineReport& report)
{
    schema::SDataOperationDiagnostic diagnostic;
    CBakedDocumentBlock exported;
    CLiveDocument document;
    TEST_EXPECT(test, (schema::export_data(report.view(), {}, exported, diagnostic) &&
        document_translation::promote(exported.document(), document)));
    collection_rejections(test, exported.document());
    // The old audit reused version 1. Bake its shorter device declaration to
    // ensure that a valid container and matching version cannot bypass admission.
    {
        CLiveDocument earlier;
        TEST_EXPECT(test, document_translation::promote(exported.document(), earlier));
        const auto child = [&](const CNodeKey parent, const char* const key)
        {
            return earlier.object_child(parent, CStringView{ key });
        };
        const CNodeKey definitions = child(child(earlier.root(), "types"), "structures");
        const CNodeKey members = child(child(definitions, "VulkanAuditDevice"), "members");
        const CNodeKey devices = child(child(earlier.root(), "data"), "VulkanAuditDevice");
        const CNodeKey rows = child(child(devices, "vulkan_devices"), "data");
        const auto shorten = [&](const CNodeKey row)
        {
            // The four new fields follow identity at ordinal seven.
            CNodeKey start = earlier.first_child(row);
            for (unsigned i = 0u; i < 7u; ++i) start = earlier.next_sibling(start);
            for (unsigned i = 0u; i < 4u; ++i)
            {
                const CNodeKey next = earlier.next_sibling(start);
                TEST_EXPECT(test, earlier.erase(start));
                start = next;
            }
        };
        shorten(members);
        for (CNodeKey row = earlier.first_child(rows); row.is_valid(); row = earlier.next_sibling(row)) shorten(row);
        TEST_EXPECT(test, earlier.erase(child(definitions, "VulkanAuditPhysicalDeviceDrmPropertiesEXT")));
        TEST_EXPECT(test, earlier.erase(child(definitions, "VulkanAuditPhysicalDevicePCIBusInfoPropertiesEXT")));
        const schema::SSchemaAssemblyPlan plan{ schema::ESchemaAssembly::existing, schema::ESchemaOutput::runtime_data_block, 1u };
        const schema::SSchemaProcessSource inputs[3]{ { &earlier } };
        schema::SSchemaProcessingDiagnostic error;
        CBakedDocumentBlock changed;
        CBaselineReport checked;
        TEST_EXPECT(test, schema::process_schema(plan, inputs, {}, changed, error));
        TEST_EXPECT(test, (checked.open(changed.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::rejected));
    }
    const CNodeKey types = document.object_child(document.root(), CStringView{ "types" });
    const CNodeKey structures = document.object_child(types, CStringView{ "structures" });
    const CNodeKey association = document.object_child(structures, CStringView{ "VulkanAuditAssociation" });
    // Changing the declaration ordinal is harmless. Swapping the first two
    // u32 members changes the definition even though both values are one.
    TEST_EXPECT(test, (document.detach(association) && document.insert_child_at(structures, association, 0u).succeeded()));
    for (const bool swap : { false, true })
    {
        if (swap)
        {
            const CNodeKey members = document.object_child(association, CStringView{ "members" });
            const CNodeKey first = document.first_child(members);
            TEST_EXPECT(test, (document.detach(first) && document.insert_child_at(members, first, 1u).succeeded()));
        }
        const schema::SSchemaAssemblyPlan plan{ schema::ESchemaAssembly::existing, schema::ESchemaOutput::runtime_data_block, 1u };
        const schema::SSchemaProcessSource inputs[3]{ { &document } };
        schema::SSchemaProcessingDiagnostic error;
        CBakedDocumentBlock changed;
        TEST_EXPECT(test, schema::process_schema(plan, inputs, {}, changed, error));
        CBaselineReport checked;
        const EBaselineValidation result = checked.open(changed.buffer_bytes().const_view(), diagnostic);
        TEST_EXPECT(test, (result == (swap ? EBaselineValidation::rejected : EBaselineValidation::valid)));
        TEST_EXPECT(test, checked.view().is_ready());
        if (!swap && checked.ready())
        {
            const CStringView name{ "VulkanAuditAssociation" };
            TEST_EXPECT(test, (checked.view().types()->find_type(name) != report.view().types()->find_type(name)));
            SBaselineComparison comparison;
            compare(test, report, checked, comparison);
            TEST_EXPECT(test, (comparison.complete && !comparison.has_changes));
        }
    }
}

static void record_cases(tests::TTestContext& test, const CByteConstView bytes, const SAuditFacts& facts,
    const platform::runtime::SReportCandidate& native)
{
    using namespace rendering_audit_v1;
    static_assert(sizeof(VulkanAuditAssociation) == sizeof(VulkanAuditQueueFamilyProperties));
    schema::SDataOperationDiagnostic diagnostic;
    CBaselineReport report, other;
    TEST_EXPECT(test, (report.open(bytes, diagnostic) == EBaselineValidation::valid));
    TEST_EXPECT(test, (other.open(bytes, diagnostic) == EBaselineValidation::valid));
    if (!report.ready() || !other.ready())
    {
        return;
    }
    const schema::CDataBlockView& view = report.view();
    const auto association = [](const schema::CDataBlockView& source, schema::CDataValueView& value)
    {
        return source.value(source.find_collection(CStringView{ "VulkanAuditAssociation" }, CStringView{ "vulkan_associations" }), 0u, value);
    };
    schema::CDataValueView row, foreign, queue, mode;
    TEST_EXPECT(test, (association(view, row) && association(other.view(), foreign)));
    TEST_EXPECT(test, view.value(view.find_collection(CStringView{ "VulkanAuditQueueFamilyProperties" },
        CStringView{ "vulkan_queues" }), 0u, queue));
    TEST_EXPECT(test, view.value(view.find_collection(CStringView{ "PlatformDisplayModeValue" },
        CStringView{ "mode_values" }), 1u, mode));
    const CAssociationReader reader = report.readers().associations;
    VulkanAuditAssociation value{};
    platform_report_v1::PlatformDisplayModeValue observed{};
    {
        tests::TAllocationFailureFixture requests;
        requests.reject_all = true;
        memory::CMemoryAllocator allocator{ &requests, &tests::allocate_with_failure, &tests::deallocate_test_memory };
        memory::CMemoryContext context{ allocator };
        tests::TMemoryContextScope scope{ &context };
        TEST_EXPECT(test, (reader.read(view, row, value) && report.readers().modes.read(view, mode, observed)));
        TEST_EXPECT(test, !requests.attempts);
    }
    TEST_EXPECT(test, ((value.device == 1u) && (value.platform_adapter == 1u) &&
        (value.match == static_cast<unsigned>(EAssociation::matched)) && (value.node_mask == 19u) &&
        !std::memcmp(value.luid, facts.devices[0].identity.deviceLUID, sizeof(value.luid))));
    TEST_EXPECT(test, !platform::reports::compare_modes(observed, native.modes[1]));
    value.device = UINT32_MAX;
    const VulkanAuditAssociation saved = value;
    const auto rejected = [&](const CAssociationReader& bound, const schema::CDataBlockView& owner,
        const schema::CDataValueView& input)
    {
        TEST_EXPECT(test, !bound.read(owner, input, value));
        TEST_EXPECT(test, !std::memcmp(&value, &saved, sizeof(value)));
    };
    rejected(reader, view, queue);
    rejected(reader, view, {});
    rejected(reader, view, foreign);
    rejected(reader, other.view(), foreign);
    report.clear();
    rejected(reader, view, row);
    TEST_EXPECT(test, (report.open(bytes, diagnostic) == EBaselineValidation::valid));
    schema::CDataValueView current;
    TEST_EXPECT(test, association(view, current));
    rejected(reader, view, current);
    rejected(report.readers().associations, view, row);
    TEST_EXPECT(test, report.readers().associations.read(view, current, value));

    // A generated structure with nested references cannot use this operation.
    schema::CDeclarationCompatibility match{ *other.view().types(), *view.types(), schema::EDeclarationMatch::definition };
    schema::TDataRecordReader<VulkanAuditDevice, k_device_type> device;
    TEST_EXPECT(test, (match.compare_named(other.view().types()->find_declaration(CStringView{ k_device_type }),
        view, device) == schema::ETypeMatchResult::mismatch));
    collection_cases(test, report);
    declaration_cases(test, report);

    // Alter the last LUID byte alone. Independent recomputation must catch it.
    schema::CDataValueView luid, last;
    CByteConstView payload;
    TEST_EXPECT(test, (view.member(current, CStringView{ "luid" }, luid) && view.element(luid, 7u, last) &&
        view.bytes(last, payload) && (payload.size() == 1u)));
    if (payload.size() != 1u) return;
    CBakedDocumentBlock altered;
    TEST_EXPECT(test, copy_audit_block(view.file_bytes(), altered, diagnostic));
    if (!altered.is_ready()) return;
    const CByteView copy = altered.buffer_bytes();
    TEST_EXPECT(test, ((copy.data() != view.file_bytes().data()) && (copy.size() == view.file_bytes().size()) &&
        (copy.align() >= schema::detail::k_data_block_alignment) &&
        ((reinterpret_cast<std::uintptr_t>(copy.data()) & (schema::detail::k_data_block_alignment - 1u)) == 0u) &&
        !std::memcmp(copy.data(), view.file_bytes().data(), copy.size())));
    const std::size_t offset = static_cast<std::size_t>(payload.data() - view.file_bytes().data());
    altered.buffer_bytes().data()[offset] ^= 1u;
    CBaselineReport forged;
    TEST_EXPECT(test, (forged.open(altered.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::rejected));
    TEST_EXPECT(test, forged.view().is_ready());
}

static void device_range_cases(tests::TTestContext& test)
{
    const SAccess access = controlled_inventory(2u);
    CAuditQuery query;
    TEST_EXPECT(test, query.begin(access));
    for (unsigned step = 0u; !query.finished() && (step < 1000u); ++step)
    {
        TEST_EXPECT(test, query.advance(access));
    }
    SAuditFacts& facts = query.facts();
    TEST_EXPECT(test, (facts.complete && (facts.devices.size() == 2u) && (facts.queues.size() == 2u)));
    if ((facts.devices.size() != 2u) || (facts.queues.size() != 2u))
    {
        return;
    }
    // Two equal-length queue slices make both a gap and an overlap representable.
    const SAuditQueue second_queue = facts.queues[1];
    facts.queues[1] = { 1u, 1u, facts.queues[0].value };
    TEST_EXPECT(test, (facts.queues.push_back(second_queue) && facts.queues.push_back({ 2u, 1u, second_queue.value })));
    facts.devices[1].queue_first = 2u;
    facts.devices[0].queue_count = facts.devices[1].queue_count = 2u;
    constexpr SAuditProvenance provenance{ 71u, 1u };
    CBakedDocumentBlock original;
    schema::CBakedDataBlock block;
    schema::SDataBlockDiagnostic storage;
    schema::CDataBlockView view;
    schema::SDataOperationDiagnostic diagnostic;
    TEST_EXPECT(test, (compose_baseline(facts, provenance, original) && block.adopt_local(std::move(original), storage) &&
        view.bind(block, {}, diagnostic) && validate_audit(view, provenance)));
    if (!view.is_ready()) return;

    // Change only a private copy. Every mutation must pass generic binding,
    // then fail domain validation with an input diagnostic.
    const auto reject = [&](const schema::CDataValueView& field, const auto replacement)
    {
        CByteConstView bytes;
        CBakedDocumentBlock copy;
        const bool ready = view.bytes(field, bytes) && (bytes.size() == sizeof(replacement)) &&
            copy_audit_block(view.file_bytes(), copy, diagnostic);
        TEST_EXPECT(test, ready);
        if (!ready) return;
        const std::size_t offset = static_cast<std::size_t>(bytes.data() - view.file_bytes().data());
        std::memcpy((copy.buffer_bytes().data() + offset), &replacement, sizeof(replacement));
        schema::CBakedDataBlock altered;
        schema::CDataBlockView checked;
        SAuditReaders readers;
        TEST_EXPECT(test, (altered.adopt_local(std::move(copy), storage) && checked.bind(altered, {}, diagnostic) &&
            !validate_audit(checked, provenance, {}, diagnostic, readers) &&
            (diagnostic.reason == schema::EDataOperationReason::invalid_input)));
    };
    const auto member = [&](const schema::CDataValueView& row, const char* const name)
    {
        schema::CDataValueView field;
        TEST_EXPECT(test, view.member(row, CStringView{ name }, field));
        return field;
    };
    const auto span = [&](const schema::CDataValueView& row, const char* const name,
        const std::int32_t first, const std::uint32_t count)
    {
        const schema::CDataValueView field = member(row, name);
        CByteConstView bytes;
        schema::SSpanReference range;
        TEST_EXPECT(test, (view.bytes(field, bytes) && (bytes.size() == sizeof(range))));
        if (bytes.size() != sizeof(range)) return;
        std::memcpy(&range, bytes.data(), sizeof(range));
        range.first = first;
        range.count = count;
        reject(field, range);
    };
    schema::CDataValueView first, second, extension, header;
    const schema::CDataEntryHandle devices = view.find_collection(CStringView{ "VulkanAuditDevice" }, CStringView{ "vulkan_devices" });
    TEST_EXPECT(test, (view.value(devices, 0u, first) && view.value(devices, 1u, second) &&
        view.value(view.find_collection(CStringView{ "VulkanAuditExtension" }, CStringView{ "vulkan_extensions" }), 0u, extension) &&
        view.value(view.find_instance(CStringView{ "RenderingAuditHeader" }, CStringView{ "rendering_audit" }), 0u, header)));
    reject(member(second, "id"), 1u);
    reject(member(extension, "device"), 2u);
    reject(member(extension, "device"), 3u);
    span(second, "properties", 0, 1u);
    span(first, "features", 0, 2u);
    span(second, "queues", 1, 2u);
    span(second, "queues", 3, 1u);
    span(second, "queues", 2, 1u); // Unclaimed tail.
    span(second, "memory_heaps", 0, 1u);
    span(second, "memory_types", 0, 1u);
    span(first, "formats", 0, 12u);
    span(second, "extensions", 0, facts.devices[1].extension_count);
    const schema::CDataValueView bounds = member(header, "bounds");
    reject(member(bounds, "devices"), 1u);
    reject(member(bounds, "queues"), 1u);
    reject(member(bounds, "extensions"), 3u);
    reject(member(bounds, "aggregate_extensions"), 7u);
    reject(member(bounds, "queues"), 257u);
    reject(member(bounds, "extensions"), 1025u);

    // The final scratch allocation stages extension names. Associations are checked one at a time.
    // An allocation failure here cannot authorise replacement of a saved file.
    SAuditReaders readers;
    tests::TAllocationFailureFixture requests;
    memory::CMemoryAllocator allocator{ &requests, &tests::allocate_with_failure, &tests::deallocate_test_memory };
    memory::CMemoryContext memory{ allocator };
    {
        tests::TMemoryContextScope scope{ &memory };
        TEST_EXPECT(test, validate_audit(view, provenance, {}, diagnostic, readers));
        const std::size_t attempts = requests.attempts;
        TEST_EXPECT(test, (attempts >= 2u));
        for (std::size_t offset = 1u; (offset <= 2u) && (offset <= attempts); ++offset)
        {
            requests = {};
            requests.fail_on = attempts - offset;
            TEST_EXPECT(test, (!validate_audit(view, provenance, {}, diagnostic, readers) && requests.failed &&
                (diagnostic.reason == schema::EDataOperationReason::allocation_failed)));
        }
    }
    TEST_EXPECT(test, memory.is_attribution_empty());
    schema::SDataOperationLimits limits;
    limits.work_credits = 1u;
    TEST_EXPECT(test, (!validate_audit(view, provenance, limits, diagnostic, readers) &&
        (diagnostic.reason == schema::EDataOperationReason::limit_exceeded) &&
        (diagnostic.limit == schema::EDataOperationLimit::work_credits)));
    TEST_EXPECT(test, validate_audit(view, provenance));
}

void baseline_validation_cases(tests::TTestContext& test, const unsigned group)
{
    if (group == 2u) device_range_cases(test);
    const SAccess access = controlled_access();
    CAuditQuery query;
    TEST_EXPECT(test, query.begin(access));
    for (unsigned step = 0u; !query.finished() && (step < 1000u); ++step) TEST_EXPECT(test, query.advance(access));
    platform::runtime::SReportCandidate native;
    TEST_EXPECT(test, baseline_platform(native));
    if (!group)
    {
        VkLayerProperties layer{};
        std::memcpy(layer.layerName, "Controlled", sizeof("Controlled"));
        TEST_EXPECT(test, (query.facts().layers.push_back(layer) && query.facts().diagnostics.records.push_back(SDiagnostic{})));
        query.facts().diagnostics.total = 1u;
        SAuditDevice& device = query.facts().devices[0];
        device.identity.deviceNodeMask = 19u;
        for (unsigned i = 0u; i < VK_LUID_SIZE; ++i)
        {
            const std::uint8_t byte = static_cast<std::uint8_t>(17u + (i * 29u));
            device.identity.deviceLUID[i] = byte;
            for (const unsigned offset : { 0u, 8u, 20u }) native.bytes[offset + i].value = byte;
        }
    }
    CBakedDocumentBlock original;
    TEST_EXPECT(test, compose_baseline(query.facts(), { 71u, 1u }, original, &native));
    if (!group)
    {
        record_cases(test, original.buffer_bytes().const_view(), query.facts(), native);
        // Duplicate LUID evidence is ambiguous to the matcher and independently
        // invalid as a Platform topology. Never select the first matching row.
        platform_report_v1::PlatformAdapter duplicate = native.adapters[0];
        duplicate.id = 2u;
        TEST_EXPECT(test, native.adapters.push_back(duplicate));
        ++native.header.adapters.count;
        CBakedDocumentBlock encoded;
        schema::CBakedDataBlock block;
        schema::SDataBlockDiagnostic storage;
        schema::CDataBlockView view;
        schema::SDataOperationDiagnostic diagnostic;
        TEST_EXPECT(test, (tests::compose_report(native, encoded) && block.adopt_local(std::move(encoded), storage) &&
            view.bind(block, {}, diagnostic) && associate_platform(query.facts(), view,
                { 71u, 1u, EQueryStatus::success, { { 7u }, 9u }, 41u, 0u, { 9u, {}, platform::reports::ELastUpdate::succeeded } })));
        TEST_EXPECT(test, ((query.facts().associations.size() == 1u) && (query.facts().associations.capacity() == 1u) &&
            (query.facts().associations[0].match == EAssociation::ambiguous) && !query.facts().associations[0].adapter));
        TEST_EXPECT(test, (platform::reports::validate_report(block, { { 7u }, 9u }, {}).reason == platform::reports::EReason::invalid_data));
    }
    const unsigned first = group << 2u;
    for (unsigned scenario = first; scenario < (first + 4u); ++scenario)
    {
        std::printf("Baseline rejected historical input %u\n", scenario);
        CBakedDocumentBlock copy;
        schema::SDataOperationDiagnostic diagnostic;
        TEST_EXPECT(test, copy_audit_block(original.buffer_bytes().const_view(), copy, diagnostic));
        schema::CBakedDataBlock block;
        schema::SDataBlockDiagnostic container;
        schema::CDataBlockView view;
        TEST_EXPECT(test, (block.adopt_local(std::move(copy), container) && view.bind(block, {}, diagnostic)));
        CByteConstView bytes = view.file_bytes();
        const auto audit = [&](const char* const field, const std::uint32_t value) noexcept
        {
            return mutate_field(view, "RenderingAuditHeader", "rendering_audit", true, { field }, value);
        };
        switch (scenario)
        {
            case 0u:
            {
                const_cast<std::uint8_t*>(bytes.data())[0] ^= 0xffu;
                break;
            }
            case 1u:
            {
                bytes = { bytes.data(), bytes.size() - 1u, bytes.align() };
                break;
            }
            case 2u:
            {
                TEST_EXPECT(test, audit("version", 2u));
                break;
            }
            case 3u:
            {
                TEST_EXPECT(test, audit("profile", 99u));
                break;
            }
            case 4u:
            {
                TEST_EXPECT(test, mutate_field(view, "RenderingAuditHeader", "rendering_audit", true, { "owner" }, UINT64_C(0)));
                break;
            }
            case 5u:
            {
                TEST_EXPECT(test, audit("platform_last_update", 255u));
                break;
            }
            case 6u:
            {
                TEST_EXPECT(test, mutate_field(view, "PlatformReportHeader", "report", true, { "capture_id" }, UINT64_C(100)));
                break;
            }
            case 7u:
            {
                TEST_EXPECT(test, mutate_field(view, "PlatformAdapter", "adapters", false, { "id" }, 0u));
                break;
            }
            case 8u:
            {
                TEST_EXPECT(test, mutate_field(view, "VulkanAuditDevice", "vulkan_devices", false, { "queues" }, schema::SSpanReference{ -1, 0, 1u }));
                break;
            }
            case 9u:
            {
                TEST_EXPECT(test, mutate_field(view, "PlatformNativeIdentity", "native_identities", false, { "bytes" }, schema::SSpanReference{ -1, 0, 1u }));
                break;
            }
            case 10u:
            {
                TEST_EXPECT(test, mutate_field(view, "PlatformDisplayModeValue", "mode_values", false, { "refresh", "denominator" }, 0u));
                break;
            }
            case 11u:
            {
                TEST_EXPECT(test, mutate_field(view, "PlatformModeCatalogue", "mode_catalogues", false, { "filter_flags" }, 0u));
                break;
            }
            case 12u:
            {
                TEST_EXPECT(test, mutate_field(view, "PlatformDisplayModeValue", "mode_values", false, { "known_fields" }, (1u << 15u)));
                break;
            }
            case 13u:
            {
                TEST_EXPECT(test, mutate_field(view, "VulkanAuditPhysicalDeviceProperties", "vulkan_properties", false,
                    { "limits", "timestampPeriod" }, std::numeric_limits<float>::quiet_NaN()));
                break;
            }
            case 14u:
            {
                // Same audit version and physical layout, different current
                // declaration. A numeric version alone cannot admit these bytes.
                static constexpr char name[] = "VulkanAuditExtent3D";
                bool changed{};
                for (std::size_t i = 0u; (i + sizeof(name)) < bytes.size(); ++i)
                {
                    if (std::memcmp(bytes.data() + i, name, (sizeof(name) - 1u)) != 0)
                    {
                        continue;
                    }
                    const_cast<std::uint8_t*>(bytes.data())[i + sizeof(name) - 3u] = '4';
                    changed = true;
                    break;
                }
                TEST_EXPECT(test, changed);
                break;
            }
            case 15u:
            {
                const std::uint16_t unsupported = UINT16_MAX;
                std::memcpy(const_cast<std::uint8_t*>(bytes.data()) + offsetof(SBakedDocumentHeader, version), &unsupported, sizeof(unsupported));
                break;
            }
        }
        CBaselineReport checked;
        TEST_EXPECT(test, (checked.open(bytes, diagnostic) == EBaselineValidation::rejected));
        TEST_EXPECT(test, (!checked.provenance().owner && (diagnostic.reason != schema::EDataOperationReason::none)));
    }
}

}   // namespace audit_tests
