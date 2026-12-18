
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    PlatformReportX11_test_cases.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    18 Dec 26
//
//  Exercise private display capability discovery and reply retirement.

#include "platform/platform_defines.hpp"
#if MV_PLATFORM_LINUX
#include "platform/native/report.hpp"
#include "tests/support/test_context.hpp"
#include "tests/support/report_fixture.hpp"
#include "tests/support/file_helpers.hpp"
#include "framework/platform/report_validation.hpp"
#include <vector>
#include <cstdlib>
#include <cstring>
#include <xcb/randr.h>
#include <xcb/dri3.h>
#include <chrono>
#include <thread>
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>

namespace
{

using namespace platform::native;
using namespace platform::reports;

struct SReplay
{
    bool randr{ true }, dri3{ true }, lost{}, send_failure{}, missing_root{};
    unsigned minor{ 6u }, polls{}, closes{}, sends{};
    EX11Query protocol_error{ EX11Query::ready };
    int connection_error{};
    xcb_get_input_focus_reply_t fence{};
    xcb_randr_query_version_reply_t randr_version{};
    xcb_dri3_query_version_reply_t dri3_version{};

    static SReplay& source(const SX11Report& state) noexcept
    {
        return *static_cast<SReplay*>(state.api.context);
    }

    static bool poll(const SX11Report& state, SX11Reply& reply) noexcept
    {
        SReplay& replay = source(state);
        if (!replay.polls++) return false;
        if (replay.lost) replay.connection_error = XCB_CONN_ERROR;
        if (replay.protocol_error == state.query)
        {
            reply.error = XCB_ACCESS;
            return true;
        }
        reply.size = 32u;
        switch (state.query)
        {
            case EX11Query::extensions:
            {
                reply.data = &replay.fence;
                reply.randr = replay.randr;
                reply.dri3 = replay.dri3;
                break;
            }
            case EX11Query::randr_version:
            {
                replay.randr_version.major_version = 1u;
                replay.randr_version.minor_version = replay.minor;
                reply.data = &replay.randr_version;
                break;
            }
            case EX11Query::dri3_version:
            {
                replay.dri3_version.major_version = 1u;
                reply.data = &replay.dri3_version;
                break;
            }
            default:
            {
                return false;
            }
        }
        return true;
    }

    SX11ReportApi api() noexcept
    {
        return {
            this, [](void* const) noexcept { return ":9.1"; },
            [](SX11Report& state, const char* const display) noexcept
            {
                state.connection = reinterpret_cast<xcb_connection_t*>(&state);
                if (!source(state).missing_root && !std::strcmp(display, ":9.1")) state.root = 42u;
            },
            [](const SX11Report& state) noexcept { return source(state).connection_error; },
            [](SX11Report& state) noexcept
            {
                ++source(state).sends;
                return !source(state).send_failure;
            },
            &poll, [](const SX11Report& state) noexcept { ++source(state).closes; }
        };
    }
};

static void replay(tests::TTestContext& tests, SReplay input, const EReason reason = EReason::none,
    const EErrorDomain domain = EErrorDomain::none, const unsigned code = 0u, const unsigned calls = 0u)
{
    {
        SReportSession session;
        session.native_calls = calls;
        for (unsigned turn = 0u; turn < 4u; ++turn)
        {
            const EReportStep step = x11_report_step(session, input.api());
            TEST_EXPECT(tests, (!session.reply_check_ns && !input.closes));
            if (step == EReportStep::failed) break;
            if (session.x11->query == EX11Query::ready)
            {
                break;
            }
        }
        TEST_EXPECT(tests, ((session.failure.reason == reason) && (session.failure.domain == domain) &&
            (session.failure.native_error == code)));
        if ((reason == EReason::none) && session.x11)
        {
            const SX11Report& state = *session.x11;
            const bool supported = input.randr && (input.minor >= 3u);
            const bool provider = supported && (input.minor >= 4u) && input.dri3;
            const bool denied = input.protocol_error == EX11Query::dri3_version;
            TEST_EXPECT(tests, ((state.query == EX11Query::ready) && !state.pending && (state.root == 42u) &&
                (state.randr.supports(3u) == supported) && (state.dri3.supports(0u) == (provider && !denied)) &&
                (state.dri3_error == (denied ? XCB_ACCESS : 0u))));
            TEST_EXPECT(tests, ((session.native_calls == (4u + input.randr + provider)) &&
                (input.polls == (input.sends + 1u))));
        }
    }
    TEST_EXPECT(tests, (input.closes == ((calls == k_native_limits.native_calls) ? 0u : 1u)));
}

using namespace platform_report_v1;
using Op = EX11Query;
using Step = EReportStep;

struct SRecord
{
    Op query{};
    std::uint32_t target{}, atom{}, timestamp{};
    std::uint8_t error{}, error_base{};
    bool randr{}, dri3{};
    std::vector<std::uint8_t> bytes;
    SDrmDevice device{};
    SDrmConnector connector{};

    void deliver(SX11Reply& reply) noexcept
    {
        reply.data = bytes.data();
        reply.size = bytes.size();
        reply.randr = randr;
        reply.dri3 = dri3;
        reply.error = error;
        reply.randr_error_base = error_base;
        reply.device = device;
        reply.connector = connector;
    }
};

struct SRecording
{
    std::vector<SRecord> records;
    std::size_t cursor{};
    bool mismatch{}, local{};

    static bool capture(const SX11Report& state, SX11Reply& reply) noexcept
    {
        if (!x11_report_api().poll(state, reply))
        {
            return false;
        }
        auto& self = *static_cast<SRecording*>(state.api.context);
        self.local = state.local;
        SRecord row{ state.query, state.target, state.atom, state.config_timestamp, reply.error, reply.randr_error_base,
            reply.randr, reply.dri3, {}, reply.device, reply.connector };
        if (reply.data)
        {
            const auto* const data = static_cast<const std::uint8_t*>(reply.data);
            row.bytes.assign(data, (data + reply.size));
        }
        self.records.push_back(std::move(row));
        return true;
    }

    static bool play(const SX11Report& state, SX11Reply& reply) noexcept
    {
        auto& self = *static_cast<SRecording*>(state.api.context);
        if (self.cursor >= self.records.size())
        {
            self.mismatch = true;
            return true;
        }
        SRecord& row = self.records[self.cursor++];
        self.mismatch |= (row.query != state.query) || (row.target != state.target) ||
            (row.atom != state.atom) || (row.timestamp != state.config_timestamp);
        row.deliver(reply);
        return true;
    }
};

static Step run(SReportSession& session, const SX11ReportApi& api) noexcept
{
    auto& h = session.candidate.header;
    h.kind = PlatformReportKind::platform_report;
    h.schema_version = k_report_version;
    h.clock = PlatformClock::system_awake_ns;
    h.visibility_scope = PlatformVisibilityScope::calling_session;
    h.platform_instance = 7u;
    h.capture_id = 9u;
    h.capture_attempts = 1u;
    h.native_limits = k_native_limits;
    h.schema_limits = schema_limits({});
    if (session.clock.read(h.capture_begin_ns).code != platform::threading::EWaitError::none)
    {
        return Step::failed;
    }
    for (unsigned turn = 0u; turn < 10000u; ++turn)
    {
        const Step result = x11_report_step(session, api);
        if (result != Step::more)
        {
            h.native_calls = session.native_calls;
            return result;
        }
        if (session.reply_check_ns)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            session.reply_check_ns = 0u;
        }
    }
    return Step::failed;
}

static bool bake(platform::runtime::SReportCandidate& rows, CBakedDocumentBlock& encoded)
{
    TPodVector<PlatformDisplayModeValue> compact;
    for (std::size_t i = 0u; i < rows.catalogues.size(); ++i)
    {
        if (!rows.compact_list(i, compact)) return false;
    }
    rows.modes = std::move(compact);
    schema::CBakedDataBlock block;
    schema::SDataBlockDiagnostic storage;
    return tests::compose_report(rows, encoded) && block.attach_asset(CAssetId{ 1u }, encoded.buffer_bytes().const_view(), storage) &&
        (validate_report(block, { { 7u }, 9u }, {}).reason == EReason::none);
}

static void connect_fixture(SX11Report& state, const char* const) noexcept
{
    state.connection = reinterpret_cast<xcb_connection_t*>(&state);
    state.root = 42u;
    state.local = true;
}

static void remote_fixture(SX11Report& state, const char* const display) noexcept
{
    connect_fixture(state, display);
    state.local = false;
}

static SX11ReportApi fixture_api(void* const context, const decltype(SX11ReportApi::poll) poll, const bool local = true) noexcept
{
    return {
        context, [](void* const) noexcept { return ":9"; },
        (local ? &connect_fixture : &remote_fixture),
        [](const SX11Report&) noexcept { return 0; },
        [](SX11Report&) noexcept { return true; },
        poll, [](const SX11Report&) noexcept {}
    };
}

//==============================================================================
//  Controlled wire replies. Change order without changing the resolved links.
//==============================================================================

enum class ECase
{
    stable, unsupported, empty, ancillary, broken_list, stale, timestamp, config, attachment,
    changed_modes, changed_monitor, changed_provider, truncated, too_many, old_version, partial_property,
    transform_change, transform_lost, duplicate, denied, vanished, partial_provider, below_minimum,
    hardware, remote, open_denied, malformed_open, no_sysfs, wrong_node, conflicting, duplicate_connector,
    separate_devices, ambiguous_connector, connector_denied, wrong_type
};

struct SServer
{
    ECase scenario{};
    bool check{}, timestamp_ok{ true };
    unsigned passes{}, opens{}, probes{};
    SRecord record;

    template<typename T>
    void append(const T& value)
    {
        const auto* const bytes = reinterpret_cast<const std::uint8_t*>(&value);
        record.bytes.insert(record.bytes.end(), bytes, (bytes + sizeof(T)));
    }

    void ids(const std::initializer_list<std::uint32_t> values)
    {
        for (const std::uint32_t value : values) append(value);
    }

    template<typename T>
    void begin(const T& header)
    {
        append(header);
        if (record.bytes.size() < 32u) record.bytes.resize(32u);
    }

    void name()
    {
        for (const char c : { 'D', 'P', '-', '1' }) append(c);
    }

    void resources()
    {
        check = passes++ != 0u;
        xcb_randr_get_screen_resources_current_reply_t data{};
        data.timestamp = (check && (scenario == ECase::timestamp)) ? 101u : 100u;
        data.config_timestamp = (check && (scenario == ECase::config)) ? 201u : 200u;
        if (scenario == ECase::empty)
        {
            begin(data);
            return;
        }
        data.num_crtcs = 2u;
        data.num_outputs = 4u;
        data.num_modes = 5u;
        begin(data);
        if (scenario == ECase::truncated) return;
        if (check) ids({ 12u, 11u, 24u, 23u, 22u, 21u });
        else ids({ 11u, 12u, 21u, 22u, 23u, 24u });
        for (unsigned n = 0u; n < 5u; ++n)
        {
            xcb_randr_mode_info_t mode{};
            mode.id = check ? (35u - n) : (31u + n);
            mode.width = 1920u;
            mode.height = 1080u;
            if (mode.id == 32u)
            {
                mode.htotal = mode.width;
                mode.vtotal = mode.height;
            }
            else
            {
                mode.dot_clock = 60000000u;
                mode.htotal = 1000u;
                mode.vtotal = 1001u;
            }
            if (mode.id == 33u)
            {
                mode.dot_clock = UINT32_MAX;
                mode.htotal = mode.vtotal = 1u;
                mode.mode_flags = XCB_RANDR_MODE_FLAG_INTERLACE;
            }
            if (mode.id == 34u) mode.mode_flags = XCB_RANDR_MODE_FLAG_DOUBLE_SCAN;
            if (mode.id == 35u) mode.mode_flags = XCB_RANDR_MODE_FLAG_INTERLACE;
            append(mode);
        }
    }

    void output(const std::uint32_t target)
    {
        xcb_randr_get_output_info_reply_t data{};
        data.connection = (target == 24u) ? XCB_RANDR_CONNECTION_DISCONNECTED : XCB_RANDR_CONNECTION_CONNECTED;
        data.name_len = 4u;
        if (target <= 22u)
        {
            data.crtc = 11u;
            if (check && (scenario == ECase::attachment)) data.crtc = 12u;
            data.num_modes = 5u;
            data.num_preferred = (check && (scenario == ECase::changed_modes)) ? 1u : 2u;
            if ((target == 21u) && (scenario == ECase::broken_list)) data.num_preferred = 6u;
            data.mm_width = 500u;
        }
        begin(data);
        if (data.num_modes)
        {
            if (check) ids({ 32u, 31u, 35u, 34u, 33u });
            else ids({ 31u, 32u, 33u, 34u, 35u });
        }
        name();
    }

    void monitors()
    {
        xcb_randr_get_monitors_reply_t data{};
        data.nMonitors = 2u;
        data.nOutputs = 3u;
        begin(data);
        for (unsigned n = 0u; n < 2u; ++n)
        {
            const bool group = check ? (n == 1u) : (n == 0u);
            xcb_randr_monitor_info_t monitor{};
            monitor.name = group ? 41u : 42u;
            monitor.primary = group;
            monitor.width = 1080u;
            monitor.height = 1920u;
            monitor.nOutput = group ? 2u : 1u;
            append(monitor);
            if (group && check) ids({ 22u, 21u });
            else if (group) ids({ 21u, 22u });
            else ids({ ((check && (scenario == ECase::changed_monitor)) ? 21u : 22u) });
        }
    }

    void answer(const SX11Report& state)
    {
        record = {};
        if ((state.query == Op::crtc) || (state.query == Op::output) || (state.query == Op::provider))
        {
            timestamp_ok &= state.config_timestamp == 200u;
        }
        if ((scenario == ECase::ancillary) && ((state.query == Op::transform) || (state.query == Op::provider) ||
            (state.query == Op::primary) || (state.query == Op::monitors) || (state.query == Op::non_desktop_atom) ||
            (state.query == Op::connector_atom)))
        {
            record.error = XCB_ACCESS;
            return;
        }
        switch (state.query)
        {
            case Op::extensions:
            {
                record.error_base = 140u;
                record.randr = scenario != ECase::unsupported;
                record.dri3 = scenario >= ECase::hardware;
                begin(xcb_get_input_focus_reply_t{});
                break;
            }
            case Op::randr_version:
            {
                xcb_randr_query_version_reply_t data{};
                data.major_version = 1u;
                data.minor_version = (scenario == ECase::old_version) ? 3u : 6u;
                if (scenario == ECase::below_minimum) data.minor_version = 2u;
                begin(data);
                break;
            }
            case Op::dri3_version:
            {
                xcb_dri3_query_version_reply_t data{};
                data.major_version = 1u;
                begin(data);
                break;
            }
            case Op::open_provider:
            {
                ++opens;
                if (scenario == ECase::open_denied)
                {
                    record.error = XCB_ACCESS;
                    return;
                }
                xcb_dri3_open_reply_t data{};
                data.nfd = (scenario == ECase::malformed_open) ? 2u : 1u;
                begin(data);
                record.device.opened = { 226u, (128u + state.target - 51u) };
                break;
            }
            case Op::device_nodes:
            {
                ++probes;
                if (scenario == ECase::no_sysfs)
                {
                    record.device.error = EACCES;
                    return;
                }
                SDrmDevice& device = record.device;
                device.opened = state.device.opened;
                device.primary = { 226u, (state.target - 50u) };
                device.render = device.opened;
                if (scenario == ECase::wrong_node) ++device.render.minor_number;
                device.pci = true;
                device.bus = state.target - 16u;
                return;
            }
            case Op::device_connector:
            {
                record.connector.id = state.connector_id;
                if (scenario == ECase::ambiguous_connector) record.connector.error = EEXIST;
                if (scenario == ECase::connector_denied) record.connector.error = EACCES;
                if (scenario == ECase::wrong_type) std::memcpy(record.connector.type, "DP", 3u);
                else std::memcpy(record.connector.type, "HDMI-A", 7u);
                return;
            }
            case Op::resources:
            {
                resources();
                break;
            }
            case Op::providers:
            {
                xcb_randr_get_providers_reply_t data{};
                data.num_providers = (scenario == ECase::empty) ? 0u : 1u;
                if ((scenario == ECase::partial_provider) || (scenario == ECase::conflicting) ||
                    (scenario == ECase::separate_devices)) data.num_providers = 2u;
                begin(data);
                if (data.num_providers) ids({ 51u });
                if (data.num_providers == 2u) ids({ 52u });
                break;
            }
            case Op::provider:
            {
                if ((state.target == 52u) && (scenario == ECase::partial_provider))
                {
                    record.error = XCB_ACCESS;
                    return;
                }
                xcb_randr_get_provider_info_reply_t data{};
                if (scenario == ECase::separate_devices)
                {
                    data.num_crtcs = (state.target == 51u) ? 1u : 0u;
                    data.num_outputs = 1u;
                    data.name_len = 4u;
                    begin(data);
                    if (data.num_crtcs) ids({ 11u });
                    ids({ (state.target - 30u) });
                    name();
                    break;
                }
                data.num_crtcs = 1u;
                data.num_outputs = (scenario == ECase::duplicate) ? 3u : 2u;
                data.name_len = 4u;
                begin(data);
                if (check) ids({ 11u, 22u, ((scenario == ECase::changed_provider) ? 23u : 21u) });
                else ids({ 11u, 21u, 22u });
                if (scenario == ECase::duplicate) ids({ 21u });
                name();
                break;
            }
            case Op::crtc:
            {
                xcb_randr_get_crtc_info_reply_t data{};
                if (scenario == ECase::stale) data.status = XCB_RANDR_SET_CONFIG_INVALID_CONFIG_TIME;
                if (state.target == 11u)
                {
                    data.mode = 31u;
                    data.num_outputs = 2u;
                    data.rotation = XCB_RANDR_ROTATION_ROTATE_90 | XCB_RANDR_ROTATION_REFLECT_X;
                    data.x = -1080;
                    data.width = 1080u;
                    data.height = 1920u;
                }
                begin(data);
                if (data.mode && check) ids({ 22u, 21u });
                else if (data.mode) ids({ 21u, 22u });
                break;
            }
            case Op::transform:
            {
                xcb_randr_get_crtc_transform_reply_t data{};
                if (check && (scenario == ECase::transform_lost))
                {
                    record.error = XCB_ACCESS;
                    return;
                }
                data.current_transform.matrix11 = (check && (scenario == ECase::transform_change)) ? 65536 : 32768;
                data.current_transform.matrix22 = data.current_transform.matrix33 = 65536;
                begin(data);
                break;
            }
            case Op::primary:
            {
                xcb_randr_get_output_primary_reply_t data{};
                data.output = (scenario == ECase::empty) ? 0u : 22u;
                begin(data);
                break;
            }
            case Op::output:
            {
                if ((scenario == ECase::denied) || (scenario == ECase::vanished))
                {
                    record.error = (scenario == ECase::denied) ? XCB_ACCESS : 140u;
                    return;
                }
                output(state.target);
                break;
            }
            case Op::connector_id_atom:
            case Op::non_desktop_atom:
            case Op::connector_atom:
            {
                xcb_intern_atom_reply_t data{};
                data.atom = 62u;
                if ((state.query == Op::connector_atom) && (scenario >= ECase::hardware) && (scenario != ECase::wrong_type))
                {
                    data.atom = 0u;
                }
                begin(data);
                break;
            }
            case Op::connector_id:
            case Op::non_desktop:
            case Op::connector:
            {
                if ((scenario == ECase::partial_property) && (state.query == Op::connector))
                {
                    record.error = XCB_ACCESS;
                    return;
                }
                xcb_randr_get_output_property_reply_t data{};
                data.format = 32u;
                data.num_items = 1u;
                data.type = (state.query == Op::connector) ? XCB_ATOM_ATOM : XCB_ATOM_INTEGER;
                begin(data);
                if (state.query == Op::connector_id)
                {
                    const bool same = (scenario == ECase::duplicate_connector) || (scenario == ECase::separate_devices);
                    ids({ (same ? 106u : (state.target + 84u)) });
                }
                else ids({ ((state.query == Op::connector) ? 63u : 1u) });
                break;
            }
            case Op::connector_name:
            case Op::monitor_name:
            {
                xcb_get_atom_name_reply_t data{};
                data.name_len = 4u;
                begin(data);
                if (state.query == Op::connector_name)
                {
                    for (const char c : { 'H', 'D', 'M', 'I' }) append(c);
                }
                else name();
                break;
            }
            case Op::monitors:
            {
                if (scenario == ECase::empty) begin(xcb_randr_get_monitors_reply_t{});
                else monitors();
                break;
            }
            default:
            {
                record.error = XCB_VALUE;
                return;
            }
        }
        record.bytes[0] = 1u;
        const std::uint32_t length = static_cast<std::uint32_t>((record.bytes.size() - 32u) >> 2u);
        std::memcpy(record.bytes.data() + 4u, &length, sizeof(length));
    }

    static bool poll(const SX11Report& state, SX11Reply& reply) noexcept
    {
        auto& self = *static_cast<SServer*>(state.api.context);
        self.answer(state);
        self.record.deliver(reply);
        return true;
    }
};

static void malformed_hardware(tests::TTestContext& tests, platform::runtime::SReportCandidate& rows)
{
    const auto reject = [&]()
    {
        CBakedDocumentBlock encoded;
        schema::CBakedDataBlock block;
        schema::SDataBlockDiagnostic storage;
        TEST_EXPECT(tests, (tests::compose_report(rows, encoded) &&
            block.attach_asset(CAssetId{ 1u }, encoded.buffer_bytes().const_view(), storage) &&
            (validate_report(block, { { 7u }, 9u }, {}).reason == EReason::invalid_data)));
    };
    PlatformNativeIdentity& first = rows.identities[rows.displays[0].identities.first + 1u];
    PlatformNativeIdentity& second = rows.identities[rows.displays[1].identities.first + 1u];
    const PlatformNativeIdentity original = first;
    ++first.address.minor_number;
    reject();
    first = original;
    first.address.connector = second.address.connector;
    reject();
    first = original;
    first.scope = PlatformIdentityScope::persistent;
    reject();
    first = original;
    first.query_id = second.query_id;
    reject();
    first = original;
    PlatformNativeIdentity& primary = rows.identities[rows.adapters[0].identities.first + 1u];
    PlatformNativeIdentity& render = rows.identities[rows.adapters[0].identities.first + 2u];
    const PlatformDeviceAddress address = render.address;
    render.address = primary.address;
    reject();
    render.address = address;
}

static void controlled(tests::TTestContext& tests, const ECase scenario, const Step expected)
{
    SServer server;
    server.scenario = scenario;
    SReportSession session;
    if (scenario == ECase::too_many) session.raw_modes = k_native_limits.total_mode_rows - 9u;
    const Step step = run(session, fixture_api(&server, &SServer::poll, (scenario != ECase::remote)));
    TEST_EXPECT(tests, ((step == expected) && server.timestamp_ok));
    if (scenario == ECase::too_many)
    {
        TEST_EXPECT(tests, (session.failure.reason == EReason::limit_exceeded));
    }
    if (scenario == ECase::denied)
    {
        TEST_EXPECT(tests, ((session.failure.domain == EErrorDomain::x11) && (session.failure.native_error == XCB_ACCESS)));
    }
    if (step != Step::finished) return;
    auto& r = session.candidate;
    CBakedDocumentBlock encoded;
    TEST_EXPECT(tests, bake(r, encoded));
    if ((scenario == ECase::unsupported) || (scenario == ECase::below_minimum))
    {
        TEST_EXPECT(tests, ((r.header.discovery == PlatformDiscovery::unsupported) && (r.header.displays.collection_id < 0)));
        return;
    }
    if (scenario == ECase::empty)
    {
        TEST_EXPECT(tests, ((r.header.discovery == PlatformDiscovery::captured) && (r.header.displays.collection_id == 0) &&
            !r.displays.size() && !r.paths.size() && !r.sources.size()));
        return;
    }
    TEST_EXPECT(tests, ((r.displays.size() == 3u) && (r.catalogues.size() == 3u) && (r.paths.size() == 2u) &&
        (r.sources.size() == 1u) && (r.paths[0].source_id == r.paths[1].source_id) &&
        (r.displays[2].active == PlatformTruth::no) && !r.catalogues[2].modes.count &&
        (r.catalogues[2].modes.collection_id == 0) && (session.raw_modes == 10u)));
    if (r.displays.size() != 3u) return;
    const PlatformSignalState& signal = r.paths[0].signal;
    TEST_EXPECT(tests, ((signal.extent.width == 1920u) && (signal.rotation.value == PlatformRotation::counterclockwise_90) &&
        (signal.physical_refresh.numerator == 60000u) && (signal.physical_refresh.denominator == 1001u) &&
        (r.sources[0].desktop.rectangle.x == -1080) && (r.sources[0].transform.reflect_x == PlatformTruth::yes) &&
        (r.displays[0].estimated_millidpi.width == 97536u) && !r.displays[0].estimated_millidpi.height));
    if (scenario == ECase::transform_lost)
    {
        TEST_EXPECT(tests, (!r.sources[0].transform.m00 &&
            (r.queries[r.sources[0].transform.query_id - 1u].status == PlatformQueryStatus::failed)));
    }
    if (scenario == ECase::duplicate)
    {
        TEST_EXPECT(tests, (!r.displays[0].adapter_id && (r.displays[1].adapter_id == 1u) &&
            (r.queries[r.header.provider_query_id - 1u].reason == PlatformQueryReason::identity_ambiguous)));
    }
    if (scenario == ECase::partial_provider)
    {
        TEST_EXPECT(tests, ((r.adapters.size() == 1u) && !r.sources[0].adapter_id && !r.displays[0].adapter_id &&
            !r.displays[1].adapter_id && (r.queries[r.header.provider_query_id - 1u].returned_count == 2u)));
    }
    if (scenario == ECase::ancillary)
    {
        TEST_EXPECT(tests, (!r.adapters.size() && !r.displays[0].adapter_id && !r.sources[0].adapter_id &&
            (r.header.monitors.collection_id < 0) && (r.displays[0].primary == PlatformTruth::unknown) &&
            !r.sources[0].transform.m00 && (r.displays[0].non_desktop == PlatformTruth::unknown)));
    }
    if (scenario == ECase::partial_property)
    {
        TEST_EXPECT(tests, ((r.displays[0].non_desktop == PlatformTruth::yes) &&
            (r.displays[0].connection.value == PlatformConnection::unknown) &&
            (r.queries[r.displays[0].properties_query_id - 1u].native_error == XCB_ACCESS)));
    }
    if (scenario == ECase::broken_list)
    {
        TEST_EXPECT(tests, ((r.catalogues[0].modes.collection_id < 0) && !r.catalogues[0].active_ordinal &&
            (r.catalogues[1].modes.count == 5u) && (signal.timing == PlatformTiming::derived)));
    }
    if (scenario >= ECase::hardware)
    {
        const bool available = (scenario == ECase::hardware) || (scenario >= ECase::conflicting);
        const bool linked = (scenario == ECase::hardware) || (scenario == ECase::separate_devices);
        const bool multiple = (scenario == ECase::separate_devices) || (scenario == ECase::conflicting);
        const unsigned expected_opens = (scenario == ECase::remote) ? 0u : (multiple ? 2u : 1u);
        TEST_EXPECT(tests, ((server.opens == expected_opens) && (r.adapters.size() == (multiple ? 2u : 1u)) &&
            (r.adapters[0].identities.count == (available ? 4u : 1u))));
        if ((scenario == ECase::open_denied) || (scenario == ECase::malformed_open) || (scenario == ECase::remote))
        {
            TEST_EXPECT(tests, !server.probes);
        }
        if (scenario == ECase::conflicting)
        {
            TEST_EXPECT(tests, (!r.sources[0].adapter_id && !r.displays[0].adapter_id && !r.displays[1].adapter_id));
        }
        for (std::size_t i = 0u; i < 2u; ++i)
        {
            const PlatformDisplay& display = r.displays[i];
            TEST_EXPECT(tests, (display.identities.count == (linked ? 2u : 1u)));
            if (!linked || (display.identities.count != 2u))
            {
                continue;
            }
            const PlatformNativeIdentity& identity = r.identities[display.identities.first + 1u];
            TEST_EXPECT(tests, ((identity.kind == PlatformNativeIdentityKind::drm_connector) &&
                (identity.address.connector == (multiple ? 106u : (105u + i))) &&
                (identity.address.major_number == 226u) && (identity.address.minor_number == display.adapter_id) &&
                (identity.scope == PlatformIdentityScope::system) &&
                (identity.permitted_uses == (PlatformIdentityUses::inspection | PlatformIdentityUses::correlation)) &&
                (display.connection.value == PlatformConnection::hdmi) && (display.connection_query_id == identity.query_id)));
        }
    }
    if ((scenario == ECase::hardware) && (r.displays[0].identities.count == 2u) &&
        (r.displays[1].identities.count == 2u) && (r.adapters[0].identities.count == 4u))
    {
        malformed_hardware(tests, r);
    }
    if (scenario == ECase::stable)
    {
        TEST_EXPECT(tests, (!server.opens && !server.probes && (r.adapters[0].identities.count == 1u)));
        TEST_EXPECT(tests, ((r.adapters.size() == 1u) && (r.displays[0].adapter_id == 1u) && !r.displays[2].adapter_id &&
            (r.sources[0].transform.m00 == 32768) && (r.monitors.size() == 2u) && (r.members.size() == 3u) &&
            (r.monitors[0].primary == PlatformTruth::yes) && (r.displays[0].primary == PlatformTruth::no) &&
            (r.displays[1].primary == PlatformTruth::yes) && (r.displays[1].connection.value == PlatformConnection::hdmi)));
        TEST_EXPECT(tests, ((r.modes.size() == 5u) && (r.catalogues[0].modes.first == r.catalogues[1].modes.first) &&
            (r.preferred.size() == 4u) && (r.header.coverage == PlatformCoverage::limited)));
        bool absent{}, unusable{}, interlaced{}, doubled{};
        for (std::size_t i = 0u; i < r.modes.size(); ++i)
        {
            const auto& mode = r.modes[i];
            absent |= mode.timing == PlatformTiming::absent;
            unusable |= mode.timing == PlatformTiming::unusable;
            interlaced |= mode.refresh.numerator == 120000u;
            doubled |= mode.refresh.numerator == 30000u;
        }
        TEST_EXPECT(tests, (absent && unusable && interlaced && doubled));
    }
}

static void native_replay(tests::TTestContext& tests)
{
    SRecording recording;
    SX11ReportApi api = x11_report_api();
    api.context = &recording;
    api.poll = &SRecording::capture;
    SReportSession live, playback;
    const Step result = run(live, api);
    TEST_EXPECT(tests, ((result == Step::finished) && !live.x11 && !recording.records.empty()));
    if (result != Step::finished) return;
    const Step replayed = run(playback, fixture_api(&recording, &SRecording::play, recording.local));
    TEST_EXPECT(tests, ((replayed == Step::finished) && !playback.x11 && !recording.mismatch &&
        (recording.cursor == recording.records.size())));
    if (replayed != Step::finished) return;
    playback.candidate.header.capture_begin_ns = live.candidate.header.capture_begin_ns;
    playback.candidate.header.capture_end_ns = live.candidate.header.capture_end_ns;
    auto& queries = playback.candidate.queries;
    const auto& observations = live.candidate.queries;
    TEST_EXPECT(tests, (observations.size() == queries.size()));
    if (observations.size() != queries.size()) return;
    for (std::size_t i = 0u; i < queries.size(); ++i)
    {
        TEST_EXPECT(tests, (!observations[i].call_count || observations[i].elapsed_ns));
        queries[i].elapsed_ns = observations[i].elapsed_ns;
    }
    CBakedDocumentBlock original, copy;
    const bool valid = bake(live.candidate, original) && bake(playback.candidate, copy);
    TEST_EXPECT(tests, valid);
    if (!valid) return;
    const CByteConstView a = original.buffer_bytes().const_view();
    const CByteConstView b = copy.buffer_bytes().const_view();
    TEST_EXPECT(tests, ((a.size() == b.size()) && !std::memcmp(a.data(), b.data(), a.size())));
    if (const char* const path = std::getenv("MORPHIC_TEST_X11_REPLAY"))
    {
        TEST_EXPECT(tests, tests::write_test_file(path, b.data(), b.size()));
    }
}

static void native_session(tests::TTestContext& tests)
{
    int descriptors[2]{};
    if (pipe(descriptors) == 0)
    {
        const SDrmDevice invalid = inspect_descriptors(descriptors, 2u);
        TEST_EXPECT(tests, (invalid.error && (fcntl(descriptors[0], F_GETFD) == -1) && (fcntl(descriptors[1], F_GETFD) == -1)));
    }
    else TEST_EXPECT(tests, false);
    if (pipe(descriptors) == 0)
    {
        const SDrmDevice invalid = inspect_descriptors(descriptors, 1u);
        close(descriptors[1]);
        TEST_EXPECT(tests, (invalid.error && (fcntl(descriptors[0], F_GETFD) == -1)));
    }
    else TEST_EXPECT(tests, false);
    const int other = open("/dev/null", (O_RDONLY | O_CLOEXEC));
    const SDrmDevice node = inspect_descriptors(&other, 1u);
    TEST_EXPECT(tests, (!node.error && (fcntl(other, F_GETFD) == -1) && inspect_device(node.opened).error));
    const char* const display = std::getenv("DISPLAY");
    if (!display || !*display)
    {
        SReportSession session;
        TEST_EXPECT(tests, ((x11_report_step(session, x11_report_api()) == Step::failed) &&
            (session.failure.domain == EErrorDomain::xcb) && (session.failure.native_error == XCB_CONN_CLOSED_PARSE_ERR) &&
            !session.native_calls));
    }
    else if (std::getenv("MORPHIC_TEST_X11_REPORT")) native_replay(tests);
    SX11ReportApi invalid = x11_report_api();
    invalid.display = [](void* const) noexcept { return "invalid"; };
    SReportSession session;
    TEST_EXPECT(tests, ((x11_report_step(session, invalid) == EReportStep::failed) &&
        (session.failure.domain == EErrorDomain::xcb) && (session.failure.native_error == XCB_CONN_CLOSED_PARSE_ERR)));
}

}   //  namespace

void run_platform_report_x11_tests(tests::TTestContext& tests)
{
    replay(tests, {});
    SReplay input;
    input.randr = false;
    replay(tests, input);
    input = {};
    input.minor = 2u;
    replay(tests, input);
    input = {};
    input.minor = 3u;
    replay(tests, input);
    input = {};
    input.dri3 = false;
    replay(tests, input);
    input = {};
    input.protocol_error = EX11Query::dri3_version;
    replay(tests, input);
    input = {};
    input.protocol_error = EX11Query::randr_version;
    replay(tests, input, EReason::native_failure, EErrorDomain::x11, XCB_ACCESS);
    input = {};
    input.lost = true;
    replay(tests, input, EReason::native_failure, EErrorDomain::xcb, XCB_CONN_ERROR);
    input = {};
    input.send_failure = true;
    replay(tests, input, EReason::native_failure, EErrorDomain::xcb, XCB_CONN_ERROR);
    input = {};
    input.missing_root = true;
    replay(tests, input, EReason::native_failure, EErrorDomain::xcb, XCB_CONN_CLOSED_INVALID_SCREEN);
    input = {};
    input.connection_error = XCB_CONN_CLOSED_MEM_INSUFFICIENT;
    replay(tests, input, EReason::allocation_failed,
        EErrorDomain::xcb, XCB_CONN_CLOSED_MEM_INSUFFICIENT);
    replay(tests, {}, EReason::limit_exceeded, EErrorDomain::none, 0u, k_native_limits.native_calls);
    replay(tests, {}, EReason::limit_exceeded, EErrorDomain::none, 0u, (k_native_limits.native_calls - 3u));
    for (const ECase scenario : { ECase::stable, ECase::unsupported, ECase::below_minimum, ECase::empty, ECase::ancillary,
        ECase::broken_list, ECase::old_version, ECase::partial_property, ECase::duplicate, ECase::partial_provider,
        ECase::transform_lost, ECase::hardware, ECase::remote, ECase::open_denied, ECase::malformed_open, ECase::no_sysfs,
        ECase::wrong_node, ECase::conflicting, ECase::duplicate_connector, ECase::separate_devices, ECase::ambiguous_connector,
        ECase::connector_denied, ECase::wrong_type })
    {
        controlled(tests, scenario, Step::finished);
    }
    for (const ECase scenario : { ECase::stale, ECase::timestamp, ECase::config, ECase::attachment,
        ECase::changed_modes, ECase::changed_monitor, ECase::changed_provider, ECase::transform_change, ECase::vanished })
    {
        controlled(tests, scenario, Step::topology_changed);
    }
    controlled(tests, ECase::denied, Step::failed);
    controlled(tests, ECase::truncated, Step::failed);
    controlled(tests, ECase::too_many, Step::failed);
    native_session(tests);
}
#endif
