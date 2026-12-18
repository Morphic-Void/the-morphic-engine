
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    baseline_platform.hpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    07 Dec 26
//
//  Controlled canonical topology using the existing Platform report author.

#pragma once

#include "tests/support/report_fixture.hpp"

namespace audit_tests
{

inline bool baseline_platform(platform::runtime::SReportCandidate& candidate, const unsigned subsidiary = 0u,
    const bool inapplicable = false) noexcept
{
    using namespace platform_report_v1;
    using Q = PlatformQueryKind;
    using A = PlatformQueryApi;
    using S = PlatformSubjectKind;
    using I = PlatformNativeIdentityKind;
    PlatformReportHeader& h = candidate.header;
    h.kind = PlatformReportKind::platform_report;
    h.schema_version = 1u;
    h.monitors = { -1, 0, 0u };
    h.platform = PlatformBackend::windows;
    h.query_profile = PlatformQueryProfile::windows_desktop_discovery_v1;
    h.clock = PlatformClock::system_awake_ns;
    h.visibility_scope = PlatformVisibilityScope::calling_session;
    h.capture_id = 9u;
    h.platform_instance = 7u;
    h.discovery = PlatformDiscovery::captured;
    h.coverage = subsidiary ? PlatformCoverage::limited : PlatformCoverage::complete;
    h.capture_attempts = 1u;
    h.native_limits = platform::reports::k_native_limits;
    h.schema_limits = platform::reports::schema_limits({});
    const auto query = [&](const Q kind, const A api, const S subject, const std::uint32_t subject_id) noexcept
    {
        PlatformQueryResult q{};
        q.id = static_cast<std::uint32_t>(candidate.queries.size()) + 1u;
        q.kind = kind;
        q.api = api;
        q.subject_kind = subject;
        q.subject_id = subject_id;
        q.status = PlatformQueryStatus::success;
        q.attempts = q.call_count = q.returned_count = 1u;
        q.diagnostic = { -1 };
        if (api == A::windows_ccd) q.native_flags = 0x51u;
        return candidate.queries.push_back(q);
    };
    if (!query(Q::inventory, A::windows_ccd, S::report, 0u) ||
        !query(Q::consistency_check, A::windows_ccd, S::report, 0u) ||
        !query(Q::desktop_annotation, A::windows_gdi_devices, S::report, 0u) ||
        !query(Q::adapter_output_inventory, A::windows_dxgi, S::report, 0u) ||
        !query(Q::adapter_identity, A::windows_display_device_info, S::adapter, 1u) ||
        !query(Q::source_identity, A::windows_display_device_info, S::source, 1u) ||
        !query(Q::display_identity, A::windows_display_device_info, S::display, 1u) ||
        !query(Q::adapter_description, A::windows_dxgi, S::adapter, 1u) ||
        !query(Q::output_description, A::windows_dxgi, S::adapter, 1u) ||
        !query(Q::desktop_annotation, A::windows_gdi_devices, S::source, 1u) ||
        !query(Q::current_desktop_settings, A::windows_gdi_settings, S::source, 1u) ||
        !query(Q::mode_catalogue, A::windows_gdi_settings, S::mode_catalogue, 1u) ||
        !query(Q::mode_catalogue, A::windows_dxgi, S::mode_catalogue, 2u))
    {
        return false;
    }
    candidate.queries[9].native_flags = 1u;
    candidate.queries[12].native_flags = 3u;
    h.inventory_query_id = 1u;
    h.consistency_query_id = 2u;
    if (subsidiary)
    {
        constexpr unsigned indices[]{ 4u, 5u, 6u, 2u, 7u, 8u };
        if (subsidiary > std::extent_v<decltype(indices)>)
        {
            return false;
        }
        PlatformQueryResult& q = candidate.queries[indices[subsidiary - 1u]];
        q.status = inapplicable ? PlatformQueryStatus::not_applicable : PlatformQueryStatus::unsupported;
        q.reason = inapplicable ? PlatformQueryReason::none : PlatformQueryReason::api_not_supported;
        q.error_domain = inapplicable ? PlatformErrorDomain::none :
            ((q.api == A::windows_dxgi) ? PlatformErrorDomain::hresult : PlatformErrorDomain::win32);
        q.native_error = inapplicable ? 0u : ((q.api == A::windows_dxgi) ? 0x887a0004u : 50u);
        q.returned_count = 0u;
        if (inapplicable) q.call_count = q.attempts = 0u;
    }
    for (std::size_t i = 0u; i < candidate.queries.size(); ++i) h.native_calls += candidate.queries[i].call_count;
    h.queries = { 1, 0, static_cast<std::uint32_t>(candidate.queries.size()) };
    h.adapters = h.sources = h.displays = h.paths = { 1, 0, 1u };
    h.mode_catalogues = { 1, 0, 2u };
    if (!candidate.bytes.push_back_zeroed(32u))
    {
        return false;
    }
    candidate.bytes[0].value = candidate.bytes[8].value = candidate.bytes[20].value = 31u;
    const auto identity = [&](const I kind, const std::uint32_t query, const schema::SSpanReference bytes,
        const char* const text = nullptr) noexcept
    {
        const std::int32_t string = text ? static_cast<std::int32_t>(candidate.text.append(text)) : -1;
        if (text && (string <= 0))
        {
            return false;
        }
        return candidate.identities.push_back({ static_cast<std::uint32_t>(candidate.identities.size()) + 1u,
            kind, query, text ? schema::SSpanReference{ -1, 0, 0u } : bytes, { string } });
    };
    const auto at = [&]() noexcept { return static_cast<std::int32_t>(candidate.identities.size()); };
    const std::int32_t adapter_first = at();
    if (!identity(I::windows_adapter_luid, 1u, { 1, 0, 8u }) || ((subsidiary != 1u) &&
        !identity(I::windows_adapter_device_path, 5u, {}, "native-adapter-path")))
    {
        return false;
    }
    const std::int32_t adapter_count = at() - adapter_first;
    const std::int32_t source_first = at();
    if (!identity(I::windows_ccd_source, 1u, { 1, 8, 12u }) || ((subsidiary != 2u) &&
        !identity(I::windows_gdi_source_name, 6u, {}, "scoped-source-name")))
    {
        return false;
    }
    const std::int32_t source_count = at() - source_first;
    const std::int32_t display_first = at();
    if (!identity(I::windows_ccd_target, 1u, { 1, 20, 12u }) || ((subsidiary != 3u) &&
        !identity(I::windows_monitor_device_path, 7u, {}, "native-monitor-path")) ||
        !identity(I::windows_monitor_interface_name, 10u, {}, "native-monitor-interface"))
    {
        return false;
    }
    const std::int32_t label = static_cast<std::int32_t>(candidate.text.append("Observed label"));
    if (label <= 0) return false;
    if (!candidate.adapters.push_back({ 1u, { (subsidiary == 5u) ? -1 : label }, 8u,
        { 1, adapter_first, static_cast<std::uint32_t>(adapter_count) }, 1u }))
    {
        return false;
    }
    for (std::size_t i = 0u; i < candidate.identities.size(); ++i)
    {
        platform::reports::identity_permissions(candidate.identities[i]);
    }
    PlatformDisplaySource source{};
    source.desktop.applicable_fields = platform::reports::windows::desktop_fields;
    source.desktop.expected_fields = platform::reports::windows::desktop_expected(4u);
    source.current_settings.applicable_fields = source.current_settings.expected_fields = platform::reports::windows::settings_fields;
    source.id = source.adapter_id = 1u;
    source.active = PlatformTruth::yes;
    source.primary = (subsidiary == 4u) ? PlatformTruth::unknown : PlatformTruth::no;
    source.desktop_attached = (subsidiary == 4u) ? PlatformTruth::unknown : PlatformTruth::yes;
    source.identities = { 1, source_first, static_cast<std::uint32_t>(source_count) };
    source.desktop.query_id = source.topology_query_id = 1u;
    source.desktop.known_fields = PlatformDesktopFields::rectangle | PlatformDesktopFields::format | PlatformDesktopFields::depth;
    source.desktop.rectangle = { 0, 0, 1920u, 1080u };
    source.desktop.format = { PlatformFormat::desktop_32bpp, 4u };
    source.desktop.bits_per_pixel = 32u;
    source.annotation_query_id = 3u;
    source.current_settings.query_id = 11u;
    source.current_settings.known_fields = PlatformDesktopFields::rectangle | PlatformDesktopFields::depth |
        PlatformDesktopFields::refresh | PlatformDesktopFields::rotation | PlatformDesktopFields::scaling;
    source.current_settings.rectangle = source.desktop.rectangle;
    source.current_settings.bits_per_pixel = 32u;
    source.current_settings.refresh = { PlatformRefreshPrecision::integer_hz, 60u, 1u };
    source.current_settings.rotation = { PlatformRotation::identity, 0u };
    source.current_settings.scaling = { PlatformScaling::preferred, 0u };
    if (!candidate.sources.push_back(source)) return false;
    PlatformDisplay display{};
    display.id = display.adapter_id = 1u;
    display.label = { (subsidiary == 3u) ? -1 : label };
    display.label_query_id = 7u;
    display.active = display.available = PlatformTruth::yes;
    display.connection = { PlatformConnection::hdmi, 5u };
    display.identities = { 1, display_first, static_cast<std::uint32_t>(at() - display_first) };
    display.state_query_id = display.connection_query_id = 1u;
    if (!candidate.displays.push_back(display))
    {
        return false;
    }
    PlatformDisplayPath path{};
    path.image_supplied = PlatformTruth::no;
    path.signal.applicable_fields = path.signal.expected_fields = platform::reports::windows::signal_fields;
    path.id = path.source_id = path.display_id = 1u;
    path.query_id = path.signal.query_id = path.desktop_image.query_id = 1u;
    path.native_flags = 1u;
    path.signal.known_fields = PlatformSignalFields::extent | PlatformSignalFields::physical_refresh |
        PlatformSignalFields::reported_refresh | PlatformSignalFields::scan | PlatformSignalFields::rotation | PlatformSignalFields::scaling;
    path.signal.extent = { 1920u, 1080u };
    path.signal.physical_refresh = path.signal.reported_refresh = { PlatformRefreshPrecision::rational, 60u, 1u };
    path.signal.scan = { PlatformScan::progressive, 1u };
    path.signal.rotation = { PlatformRotation::identity, 1u };
    path.signal.scaling = { PlatformScaling::identity, 1u };
    if (!candidate.paths.push_back(path)) return false;
    for (unsigned i = 0u; i < 2u; ++i)
    {
        PlatformModeCatalogue catalogue{};
        platform::reports::windows::catalogue_fields(catalogue, (i != 0u));
        catalogue.id = i + 1u;
        catalogue.adapter_id = catalogue.source_id = 1u;
        catalogue.query_id = i + 12u;
        catalogue.scope = i ? PlatformModeScope::native_output : PlatformModeScope::source;
        catalogue.filter_flags = i ? 60u : 3u;
        if (i) catalogue.format_filter = { PlatformFormat::rgba8_unorm, 28u };
        catalogue.modes = { 1, static_cast<std::int32_t>(i), 1u };
        PlatformDisplayModeValue mode{};
        mode.known_fields = PlatformModeFields::extent | PlatformModeFields::refresh;
        mode.extent = { 1920u, 1080u };
        mode.refresh = { i ? PlatformRefreshPrecision::rational : PlatformRefreshPrecision::integer_hz, 60u, 1u };
        if (i)
        {
            mode.known_fields |= PlatformModeFields::scan | PlatformModeFields::scaling;
            mode.scan = { PlatformScan::progressive, 1u };
            mode.scaling = { PlatformScaling::unspecified, 0u };
        }
        else
        {
            mode.known_fields |= PlatformModeFields::depth | PlatformModeFields::scan | PlatformModeFields::rotation;
            mode.bits_per_pixel = 32u;
            mode.scan = { PlatformScan::progressive, 0u };
            mode.rotation = { PlatformRotation::identity, 0u };
        }
        if (!candidate.catalogues.push_back(catalogue) || !candidate.modes.push_back(mode))
        {
            return false;
        }
    }
    h.native_identities = { 1, 0, static_cast<std::uint32_t>(candidate.identities.size()) };
    return true;
}

}   // namespace audit_tests
