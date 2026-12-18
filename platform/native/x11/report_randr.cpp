
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    report_randr.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    18 Dec 26
//
//  Translate checked RandR replies and verify attachment and mode relationships
//  against a second observation on the same private connection.

#include "platform/platform_defines.hpp"
#if MV_PLATFORM_LINUX
#include "native/report.hpp"
#include "text/utf8_string.hpp"
#include <algorithm>
#include <cerrno>
#include <xcb/dri3.h>
#include <cstring>
#include <xcb/randr.h>

namespace platform::native
{

using namespace platform_report_v1;
using reports::EReason;
using Query = PlatformQueryKind;
using Subject = PlatformSubjectKind;
using Status = PlatformQueryStatus;
using Reason = PlatformQueryReason;
using Identity = PlatformNativeIdentityKind;
using Step = EReportStep;
using Op = EX11Query;
using Span = schema::SSpanReference;

static constexpr PlatformNativeLimits limits = reports::k_native_limits;
static constexpr Span absent{ -1, 0, 0u };

static Span span(const std::size_t count, const std::size_t first = 0u) noexcept
{
    return { count ? 1 : 0, static_cast<std::int32_t>(first), static_cast<std::uint32_t>(count) };
}

static PlatformTruth truth(const bool value) noexcept
{
    return value ? PlatformTruth::yes : PlatformTruth::no;
}

static std::size_t padded(const std::size_t size) noexcept
{
    return (size + 3u) & ~std::size_t{ 3u };
}

// XCB accessors trust every embedded count. Check the fixed part and the
// complete variable tail before using any generated list or name accessor.
template<typename T>
static const T* fixed(const SX11Reply& reply) noexcept
{
    if (reply.error || !reply.data || (reply.size < std::max(sizeof(T), std::size_t{ 32u })))
    {
        return nullptr;
    }
    const T* const row = static_cast<const T*>(reply.data);
    return ((row->response_type == 1u) && (row->length == ((reply.size - 32u) >> 2u))) ? row : nullptr;
}

static PlatformDisplayModeValue translate(const xcb_randr_mode_info_t& mode) noexcept
{
    PlatformDisplayModeValue result{};
    const bool interlaced = (mode.mode_flags & XCB_RANDR_MODE_FLAG_INTERLACE) != 0u;
    result.extent = { mode.width, mode.height };
    result.scan = { interlaced ? PlatformScan::interlaced_unspecified : PlatformScan::progressive, mode.mode_flags };
    result.known_fields = PlatformModeFields::extent | PlatformModeFields::scan;
    // A 32-bit clock and two 16-bit totals each leave space for one
    // doubling in 64 bits. Narrow only the reduced fraction.
    std::uint64_t numerator = mode.dot_clock;
    std::uint64_t denominator = static_cast<std::uint64_t>(mode.htotal) * mode.vtotal;
    // Nested servers can repeat the pixel extent in the totals with no
    // clock or sync information. These placeholders supply no timing.
    const bool supplied = mode.dot_clock || mode.hsync_start || mode.hsync_end || mode.hskew ||
        mode.vsync_start || mode.vsync_end || (mode.htotal && (mode.htotal != mode.width)) ||
        (mode.vtotal && (mode.vtotal != mode.height));
    result.timing = supplied ? PlatformTiming::unusable : PlatformTiming::absent;
    if (!numerator || !denominator)
    {
        return result;
    }
    if (interlaced) numerator <<= 1u;
    if (mode.mode_flags & XCB_RANDR_MODE_FLAG_DOUBLE_SCAN) denominator <<= 1u;
    const std::uint64_t divisor = reports::common_divisor(numerator, denominator);
    numerator /= divisor;
    denominator /= divisor;
    if ((numerator <= UINT32_MAX) && (denominator <= UINT32_MAX))
    {
        result.timing = PlatformTiming::derived;
        result.refresh = { PlatformRefreshPrecision::rational, static_cast<std::uint32_t>(numerator),
            static_cast<std::uint32_t>(denominator) };
        result.known_fields |= PlatformModeFields::refresh;
    }
    return result;
}

struct SResource
{
    std::uint32_t xid{}, id{};
    // The CRTC and output describe the attachment independently.
    std::uint32_t attached{}, crtc{}, mode{}, first{}, count{};
    std::uint16_t rotation{};
    std::uint8_t connection{};
    std::uint64_t providers{};
    bool ambiguous{};
    SDrmDevice device;
    std::uint32_t connector_id{}, connector_query{};
    PlatformConnection connector_type{};
};

struct SModeLink
{
    std::uint32_t id{};
    bool preferred{};
};

static bool ordered_ids(TPodVector<SResource>& rows, const std::uint32_t* const ids, const std::size_t count) noexcept
{
    if (!count) return true;
    if (!rows.push_back_zeroed(count)) return false;
    for (std::size_t i = 0u; i < count; ++i) rows[i].xid = ids[i];
    std::sort(rows.data(), (rows.data() + count), [](const SResource& a, const SResource& b) noexcept { return a.xid < b.xid; });
    return true;
}

static SResource* find(TPodVector<SResource>& rows, const std::uint32_t xid) noexcept
{
    for (std::size_t i = 0u; i < rows.size(); ++i)
    {
        if (rows[i].xid == xid) return &rows[i];
    }
    return nullptr;
}

//==============================================================================
//  One attempt. Sorted XIDs are private lookup keys, never report identifiers.
//==============================================================================

struct SRandR
{
    explicit SRandR(SReportSession& session) noexcept : s{ session }, x{ *s.x11 }, r{ s.candidate }, h{ r.header } {}

    SReportSession& s;
    SX11Report& x;
    runtime::SReportCandidate& r;
    PlatformReportHeader& h;
    TPodVector<SResource> crtcs, outputs, providers;
    TPodVector<xcb_randr_mode_info_t> modes;
    TPodVector<SModeLink> links;
    TPodVector<std::uint32_t> monitor_names;
    std::uint32_t timestamp{}, primary{}, ordinal{}, check_start{};
    bool checking{}, incomplete_membership{};

    void charge(const std::uint32_t id) noexcept
    {
        x.timed_query = checking ? h.consistency_query_id : id;
    }

    Step core_error(const SX11Reply& reply, const std::uint8_t resource_error) noexcept
    {
        if (x.randr_error_base && (reply.error == (x.randr_error_base + resource_error)))
        {
            return Step::topology_changed;
        }
        s.failure = { reports::EStage::capture, EReason::native_failure, reports::EErrorDomain::x11, reply.error };
        return Step::failed;
    }

    Step fail(const EReason reason = EReason::invalid_data) noexcept
    {
        s.failure = { reports::EStage::capture, reason };
        return Step::failed;
    }

    Step next(const Op op, const std::uint32_t target = 0u) noexcept
    {
        x.query = op;
        x.target = target;
        return Step::more;
    }

    PlatformQueryResult& q(const std::uint32_t id) noexcept { return r.queries[id - 1u]; }

    std::uint32_t query(const Query kind, const Subject subject = Subject::report,
        const std::uint32_t id = 0u, const std::uint32_t count = 0u) noexcept
    {
        PlatformQueryResult row{};
        row.id = static_cast<std::uint32_t>(r.queries.size()) + 1u;
        row.kind = kind;
        row.api = PlatformQueryApi::x11_randr;
        row.subject_kind = subject;
        row.subject_id = id;
        row.returned_count = count;
        row.status = Status::success;
        row.attempts = row.call_count = 1u;
        row.diagnostic = { -1 };
        return r.queries.push_back(row) ? row.id : 0u;
    }

    void limit(const std::uint32_t id, const Status status, const Reason reason, const std::uint8_t error = 0u) noexcept
    {
        h.coverage = PlatformCoverage::limited;
        PlatformQueryResult& result = q(id);
        result.status = status;
        result.reason = reason;
        if (error)
        {
            result.error_domain = PlatformErrorDomain::x11;
            result.native_error = error;
        }
        if (status == Status::blocked)
        {
            result.call_count = result.attempts = 0u;
            result.blocked_by_query_id = h.inventory_query_id;
        }
    }

    bool label(schema::STextReference& text, const std::uint8_t* const bytes, const std::size_t count,
        const std::uint32_t query_id) noexcept
    {
        text = { -1 };
        std::size_t measured{};
        if (!count || !utf8_string::validate_and_measure(bytes, count, utf8_string::ELiteralNulPolicy::reject, measured))
        {
            limit(query_id, Status::success, Reason::value_not_reported);
            return true;
        }
        const std::size_t id = r.text.append(bytes, count);
        if (!id || (id > INT32_MAX))
        {
            return false;
        }
        text.string_value_id = static_cast<std::int32_t>(id);
        return true;
    }

    bool evidence(Span& range, const Identity kind, const PlatformDeviceAddress& address, const std::uint32_t query_id) noexcept
    {
        PlatformNativeIdentity row{};
        row.id = static_cast<std::uint32_t>(r.identities.size()) + 1u;
        row.kind = kind;
        row.query_id = query_id;
        row.address = address;
        row.text = { -1 };
        row.bytes = absent;
        reports::identity_permissions(row);
        if (!range.count) range = span(1u, r.identities.size());
        else ++range.count;
        return r.identities.push_back(row);
    }

    bool identity(Span& range, const Identity kind, const std::uint32_t xid, const std::uint32_t query_id) noexcept
    {
        PlatformDeviceAddress address{};
        address.xid = xid;
        return evidence(range, kind, address, query_id);
    }

    void device_error(const std::uint32_t id, const int error, const Status status = Status::failed) noexcept
    {
        const Reason reason = (error == EEXIST) ? Reason::identity_ambiguous :
            (((error == EACCES) || (error == EPERM)) ? Reason::access_denied : Reason::native_failure);
        limit(id, status, reason);
        q(id).error_domain = PlatformErrorDomain::linux_errno;
        q(id).native_error = static_cast<std::uint32_t>(error);
    }

    std::uint32_t owner(const SResource& item) noexcept
    {
        if (incomplete_membership || item.ambiguous || !item.providers)
        {
            return 0u;
        }
        if (item.providers & (item.providers - 1u))
        {
            limit(h.provider_query_id, Status::success, Reason::identity_ambiguous);
            return 0u;
        }
        for (std::size_t i = 0u; i < providers.size(); ++i)
        {
            if (item.providers == (UINT64_C(1) << i))
            {
                return providers[i].id;
            }
        }
        return 0u;
    }

    const xcb_randr_mode_info_t* mode(const std::uint32_t id) const noexcept
    {
        if (!modes.size()) return nullptr;
        const auto* const end = modes.data() + modes.size();
        const auto* const it = std::lower_bound(modes.data(), end, id,
            [](const auto& row, const std::uint32_t key) noexcept { return row.id < key; });
        return ((it != end) && (it->id == id)) ? it : nullptr;
    }

    Step resources(const SX11Reply& reply) noexcept;
    Step provider_list(const SX11Reply& reply) noexcept;
    Step provider(const SX11Reply& reply) noexcept;
    Step next_provider() noexcept;
    Step open_provider(const SX11Reply& reply) noexcept;
    Step device_nodes(const SX11Reply& reply) noexcept;
    Step connector_property(const SX11Reply& reply) noexcept;
    Step device_connector(const SX11Reply& reply) noexcept;
    Step crtc(const SX11Reply& reply) noexcept;
    Step transform(const SX11Reply& reply) noexcept;
    Step selection(const SX11Reply& reply) noexcept;
    Step output(const SX11Reply& reply) noexcept;
    Step property(const SX11Reply& reply) noexcept;
    Step monitors(const SX11Reply& reply) noexcept;
    Step monitor_name(const SX11Reply& reply) noexcept;
    Step next_crtc() noexcept;
    Step next_output() noexcept;
    Step complete_pass() noexcept;
    Step finish() noexcept;
};

SX11Report::SX11Report(const SX11ReportApi& source) noexcept : api{ source } {}

SX11Report::~SX11Report() noexcept
{
    if (connection) api.disconnect(*this);
}

Step SRandR::finish() noexcept
{
    // A failed provider lookup can conceal a second claimant. A duplicate
    // within one provider only disqualifies the affected resource.
    for (std::size_t i = 0u; i < crtcs.size(); ++i)
    {
        const SResource& row = crtcs[i];
        if (row.id && (incomplete_membership || row.ambiguous)) r.sources[row.id - 1u].adapter_id = 0u;
    }
    for (std::size_t i = 0u; i < outputs.size(); ++i)
    {
        const SResource& row = outputs[i];
        if (!row.id) continue;
        PlatformDisplay& display = r.displays[row.id - 1u];
        if (!identity(display.identities, Identity::randr_output, row.xid, display.state_query_id))
        {
            return fail(EReason::allocation_failed);
        }
        if (incomplete_membership || row.ambiguous)
        {
            display.adapter_id = r.catalogues[row.id - 1u].adapter_id = 0u;
        }
        if (!row.connector_query || (q(row.connector_query).status != Status::success))
        {
            continue;
        }
        // A connector number is local to a primary node. Do not turn a
        // duplicate claim or lost ownership on the second pass into a link.
        bool unique = display.adapter_id != 0u;
        for (std::size_t n = 0u; n < outputs.size(); ++n)
        {
            if ((n != i) && (outputs[n].connector_id == row.connector_id) && (outputs[n].device.primary == row.device.primary))
            {
                unique = false;
            }
        }
        if (!unique)
        {
            limit(row.connector_query, Status::failed, Reason::identity_ambiguous);
            continue;
        }
        PlatformDeviceAddress address{};
        address.major_number = row.device.primary.major_number;
        address.minor_number = row.device.primary.minor_number;
        address.connector = row.connector_id;
        if (!evidence(display.identities, Identity::drm_connector, address, row.connector_query))
        {
            return fail(EReason::allocation_failed);
        }
        q(row.connector_query).returned_count = 1u;
        if ((display.connection.value == PlatformConnection::unknown) && (row.connector_type != PlatformConnection::unknown))
        {
            display.connection.value = row.connector_type;
            display.connection_query_id = row.connector_query;
        }
    }
    const bool unsupported = h.discovery == PlatformDiscovery::unsupported;
    const bool no_providers = unsupported || (q(h.provider_query_id).status != Status::success);
    const bool no_monitors = unsupported || (q(h.monitor_query_id).status != Status::success);
    h.adapters = no_providers ? absent : span(r.adapters.size());
    h.sources = unsupported ? absent : span(r.sources.size());
    h.paths = unsupported ? absent : span(r.paths.size());
    h.displays = unsupported ? absent : span(r.displays.size());
    h.mode_catalogues = unsupported ? absent : span(r.catalogues.size());
    h.monitors = no_monitors ? absent : span(r.monitors.size());
    h.native_identities = span(r.identities.size());
    h.queries = span(r.queries.size());
    // Setup, extension negotiation and inactive resources belong to inventory.
    // All rechecks share one consistency outcome. Never charge a call twice.
    if (!unsupported) q(h.consistency_query_id).call_count = s.native_calls - check_start;
    std::uint32_t calls = s.native_calls - x.initial_calls;
    for (std::size_t i = 1u; i < r.queries.size(); ++i)
    {
        if (r.queries[i].call_count > calls) return fail();
        calls -= r.queries[i].call_count;
    }
    if (!calls) return fail();
    q(h.inventory_query_id).call_count = calls;
    return Step::finished;
}

Step begin_randr(SReportSession& session) noexcept
{
    SX11Report& x = *session.x11;
    if (!x.topology.emplace(session))
    {
        session.failure = { reports::EStage::capture, EReason::allocation_failed };
        return Step::failed;
    }
    SRandR& state = *x.topology;
    PlatformReportHeader& h = state.h;
    h.platform = PlatformBackend::linux_x11;
    h.query_profile = PlatformQueryProfile::linux_x11_randr_v1;
    h.discovery = PlatformDiscovery::captured;
    h.coverage = PlatformCoverage::complete;
    h.inventory_query_id = state.query(Query::inventory);
    h.consistency_query_id = state.query(Query::consistency_check);
    if (!h.inventory_query_id || !h.consistency_query_id)
    {
        return state.fail(EReason::allocation_failed);
    }
    state.q(h.inventory_query_id).elapsed_ns = x.setup_ns;
    const std::uint32_t version = reports::randr_version(x.randr.major, x.randr.minor);
    state.q(h.inventory_query_id).native_flags = state.q(h.consistency_query_id).native_flags = version;
    if (!x.randr.supports(3u))
    {
        h.discovery = PlatformDiscovery::unsupported;
        state.limit(h.inventory_query_id, Status::unsupported, Reason::api_not_supported);
        state.limit(h.consistency_query_id, Status::blocked, Reason::dependency_missing);
        return state.finish();
    }
    h.provider_query_id = state.query(Query::provider_inventory);
    h.monitor_query_id = state.query(Query::logical_monitors);
    h.primary_query_id = state.query(Query::primary_output);
    if (!h.provider_query_id || !h.monitor_query_id || !h.primary_query_id)
    {
        return state.fail(EReason::allocation_failed);
    }
    if (!x.randr.supports(4u)) state.limit(h.provider_query_id, Status::blocked, Reason::api_not_supported);
    if (!x.randr.supports(5u)) state.limit(h.monitor_query_id, Status::blocked, Reason::api_not_supported);
    return state.next(Op::resources);
}

Step SRandR::resources(const SX11Reply& reply) noexcept
{
    charge(h.inventory_query_id);
    const auto* const data = fixed<xcb_randr_get_screen_resources_current_reply_t>(reply);
    if (!data || (reply.size != (sizeof(*data) + ((data->num_outputs + data->num_crtcs) * sizeof(std::uint32_t)) +
        (data->num_modes * sizeof(xcb_randr_mode_info_t)) + padded(data->names_len))))
    {
        return fail();
    }
    if ((data->num_outputs > limits.outputs) || (data->num_crtcs > limits.sources) || (data->num_modes > limits.total_mode_rows))
    {
        return fail(EReason::limit_exceeded);
    }
    if (checking && ((timestamp != data->timestamp) || (x.config_timestamp != data->config_timestamp) ||
        (modes.size() != data->num_modes) || (outputs.size() != data->num_outputs) || (crtcs.size() != data->num_crtcs)))
    {
        return Step::topology_changed;
    }
    timestamp = data->timestamp;
    x.config_timestamp = data->config_timestamp;
    TPodVector<SResource> current_crtcs, current_outputs;
    if (!ordered_ids(current_crtcs, xcb_randr_get_screen_resources_current_crtcs(data), data->num_crtcs) ||
        !ordered_ids(current_outputs, xcb_randr_get_screen_resources_current_outputs(data), data->num_outputs))
    {
        return fail(EReason::allocation_failed);
    }
    for (const auto* const list : { &current_crtcs, &current_outputs })
    {
        const auto& prior = (list == &current_crtcs) ? crtcs : outputs;
        for (std::size_t i = 0u; i < list->size(); ++i)
        {
            const std::uint32_t id = (*list)[i].xid;
            if (!id || (i && ((*list)[i - 1u].xid == id)))
            {
                return fail();
            }
            if (checking && (prior[i].xid != id))
            {
                return Step::topology_changed;
            }
        }
    }
    TPodVector<xcb_randr_mode_info_t> current;
    if (data->num_modes)
    {
        if (!current.push_back(xcb_randr_get_screen_resources_current_modes(data), data->num_modes))
        {
            return fail(EReason::allocation_failed);
        }
        std::sort(current.data(), (current.data() + current.size()), [](const auto& a, const auto& b) noexcept { return a.id < b.id; });
    }
    std::size_t names{};
    for (std::size_t i = 0u; i < current.size(); ++i)
    {
        const auto& item = current[i];
        if (!item.id || (i && (item.id == current[i - 1u].id)))
        {
            return fail();
        }
        names += item.name_len;
        if (checking && std::memcmp(&item, &modes[i], sizeof(item)))
        {
            return Step::topology_changed;
        }
    }
    if (names != data->names_len) return fail();
    if (!checking)
    {
        crtcs = std::move(current_crtcs);
        outputs = std::move(current_outputs);
        modes = std::move(current);
    }
    ordinal = 0u;
    if (q(h.provider_query_id).status == Status::success)
    {
        return next(Op::providers);
    }
    return next_crtc();
}

Step SRandR::provider_list(const SX11Reply& reply) noexcept
{
    charge(h.provider_query_id);
    const auto* const data = fixed<xcb_randr_get_providers_reply_t>(reply);
    if (!data || (reply.size != (32u + (data->num_providers * sizeof(std::uint32_t)))))
    {
        if (checking)
        {
            limit(h.provider_query_id, Status::success, Reason::native_failure, reply.error);
            incomplete_membership = true;
        }
        else limit(h.provider_query_id, Status::failed, Reason::native_failure, reply.error);
        return next_crtc();
    }
    static_assert(limits.adapters_per_backend <= 64u);
    if (data->num_providers > limits.adapters_per_backend)
    {
        return fail(EReason::limit_exceeded);
    }
    TPodVector<SResource> current;
    if (!ordered_ids(current, xcb_randr_get_providers_providers(data), data->num_providers))
    {
        return fail(EReason::allocation_failed);
    }
    if (checking && (current.size() != providers.size()))
    {
        return Step::topology_changed;
    }
    for (std::size_t i = 0u; i < current.size(); ++i)
    {
        if (!current[i].xid || (i && (current[i - 1u].xid == current[i].xid)))
        {
            return fail();
        }
        if (checking && (providers[i].xid != current[i].xid))
        {
            return Step::topology_changed;
        }
    }
    if (!checking)
    {
        providers = std::move(current);
        q(h.provider_query_id).returned_count = data->num_providers;
    }
    if (!providers.size()) return next_crtc();
    return next(Op::provider, providers[0].xid);
}

Step SRandR::provider(const SX11Reply& reply) noexcept
{
    charge(h.provider_query_id);
    SResource& item = providers[ordinal];
    const auto* const data = fixed<xcb_randr_get_provider_info_reply_t>(reply);
    if (data && ((data->status == XCB_RANDR_SET_CONFIG_INVALID_CONFIG_TIME) ||
        (data->status == XCB_RANDR_SET_CONFIG_INVALID_TIME)))
    {
        return Step::topology_changed;
    }
    const bool valid = data && !data->status && (data->num_crtcs <= limits.sources) &&
        (data->num_outputs <= limits.outputs) && (data->num_associated_providers <= limits.adapters_per_backend) &&
        (reply.size == (32u + padded(data->name_len) +
        ((data->num_crtcs + data->num_outputs + (data->num_associated_providers << 1u)) * sizeof(std::uint32_t))));
    if (!valid)
    {
        if (!checking) ++q(h.provider_query_id).call_count;
        limit(h.provider_query_id, Status::success, Reason::native_failure, reply.error);
        incomplete_membership = true;
    }
    else if (!checking || item.id)
    {
        if (!checking)
        {
            PlatformAdapter adapter{};
            adapter.id = item.id = static_cast<std::uint32_t>(r.adapters.size()) + 1u;
            adapter.discovery_query_id = h.provider_query_id;
            adapter.label_query_id = query(Query::adapter_description, Subject::adapter, item.id);
            charge(adapter.label_query_id);
            if (!adapter.label_query_id || !identity(adapter.identities, Identity::randr_provider, item.xid, adapter.label_query_id) ||
                !label(adapter.label, reinterpret_cast<const std::uint8_t*>(xcb_randr_get_provider_info_name(data)),
                    data->name_len, adapter.label_query_id) || !r.adapters.push_back(adapter))
            {
                return fail(EReason::allocation_failed);
            }
        }
        const std::uint64_t bit = UINT64_C(1) << ordinal;
        const auto membership = [&](TPodVector<SResource>& rows, const std::uint32_t* const ids, const std::size_t count)
        {
            bool seen[limits.outputs]{};
            static_assert(limits.sources <= limits.outputs);
            for (std::size_t i = 0u; i < count; ++i)
            {
                SResource* const row = find(rows, ids[i]);
                if (!row)
                {
                    limit(h.provider_query_id, Status::success, Reason::identity_ambiguous);
                    continue;
                }
                const std::size_t index = static_cast<std::size_t>(row - rows.data());
                if (seen[index])
                {
                    row->ambiguous = true;
                    limit(h.provider_query_id, Status::success, Reason::identity_ambiguous);
                    continue;
                }
                seen[index] = true;
                if (!checking) row->providers |= bit;
            }
            if (checking)
            {
                for (std::size_t i = 0u; i < rows.size(); ++i)
                {
                    if (seen[i] != static_cast<bool>(rows[i].providers & bit))
                    {
                        return false;
                    }
                }
            }
            return true;
        };
        if (!membership(crtcs, xcb_randr_get_provider_info_crtcs(data), data->num_crtcs) ||
            !membership(outputs, xcb_randr_get_provider_info_outputs(data), data->num_outputs))
        {
            return Step::topology_changed;
        }
    }
    if (!checking && item.id)
    {
        if (x.local && x.dri3.supports(0u))
        {
            return next(Op::open_provider, item.xid);
        }
        const std::uint32_t id = query(Query::device_identity, Subject::adapter, item.id);
        if (!id) return fail(EReason::allocation_failed);
        q(id).api = PlatformQueryApi::x11_dri3;
        const Reason reason = x.dri3_error ? Reason::native_failure :
            (x.local ? Reason::api_not_supported : Reason::dependency_missing);
        limit(id, Status::blocked, reason, x.dri3_error);
    }
    return next_provider();
}

Step SRandR::open_provider(const SX11Reply& reply) noexcept
{
    const std::uint32_t id = query(Query::device_identity, Subject::adapter, providers[ordinal].id);
    if (!id) return fail(EReason::allocation_failed);
    charge(id);
    q(id).api = PlatformQueryApi::x11_dri3;
    const auto* const data = fixed<xcb_dri3_open_reply_t>(reply);
    if (!data || (reply.size != 32u) || (data->nfd != 1u))
    {
        limit(id, Status::failed, ((reply.error == XCB_ACCESS) ? Reason::access_denied : Reason::native_failure), reply.error);
        return next_provider();
    }
    if (reply.device.error || !reply.device.opened.major_number)
    {
        device_error(id, (reply.device.error ? reply.device.error : ENODEV));
        return next_provider();
    }
    q(id).returned_count = 1u;
    x.device = reply.device;
    return next(Op::device_nodes, providers[ordinal].xid);
}

Step SRandR::device_nodes(const SX11Reply& reply) noexcept
{
    SResource& provider = providers[ordinal];
    const std::uint32_t id = query(Query::device_identity, Subject::adapter, provider.id);
    if (!id) return fail(EReason::allocation_failed);
    charge(id);
    q(id).api = PlatformQueryApi::linux_sysfs;
    const SDrmDevice& observed = reply.device;
    if (!(observed.opened == x.device.opened) ||
        (!(observed.primary == observed.opened) && !(observed.render == observed.opened)) ||
        (observed.primary == observed.render))
    {
        if (observed.error) device_error(id, observed.error);
        else limit(id, Status::failed, Reason::identity_ambiguous);
        return next_provider();
    }
    provider.device = observed;
    Span& range = r.adapters[provider.id - 1u].identities;
    const auto append = [&](const Identity kind, const SDrmNode node) noexcept
    {
        if (!node.major_number) return true;
        PlatformDeviceAddress address{};
        address.major_number = node.major_number;
        address.minor_number = node.minor_number;
        ++q(id).returned_count;
        return evidence(range, kind, address, id);
    };
    if (!append(Identity::drm_primary, observed.primary) || !append(Identity::drm_render, observed.render))
    {
        return fail(EReason::allocation_failed);
    }
    if (observed.pci)
    {
        PlatformDeviceAddress address{};
        address.domain = observed.domain;
        address.bus = observed.bus;
        address.device = observed.device;
        address.function_number = observed.function;
        if (!evidence(range, Identity::pci_address, address, id))
        {
            return fail(EReason::allocation_failed);
        }
        ++q(id).returned_count;
    }
    if (observed.error) device_error(id, observed.error, Status::success);
    return next_provider();
}

Step SRandR::next_provider() noexcept
{
    if (++ordinal < providers.size())
    {
        return next(Op::provider, providers[ordinal].xid);
    }
    ordinal = 0u;
    return next_crtc();
}

Step SRandR::next_crtc() noexcept
{
    if (ordinal < crtcs.size())
    {
        return next(Op::crtc, crtcs[ordinal].xid);
    }
    ordinal = 0u;
    return next(Op::primary);
}

Step SRandR::crtc(const SX11Reply& reply) noexcept
{
    charge(h.inventory_query_id);
    if (reply.error)
    {
        return core_error(reply, XCB_RANDR_BAD_CRTC);
    }
    const auto* const data = fixed<xcb_randr_get_crtc_info_reply_t>(reply);
    if (!data) return fail();
    if ((data->status == XCB_RANDR_SET_CONFIG_INVALID_CONFIG_TIME) || (data->status == XCB_RANDR_SET_CONFIG_INVALID_TIME))
    {
        return Step::topology_changed;
    }
    if (data->status) return fail(EReason::native_failure);
    if ((reply.size != (32u + ((data->num_outputs + data->num_possible_outputs) * sizeof(std::uint32_t)))) ||
        (data->num_outputs > outputs.size()) || (static_cast<bool>(data->mode) != static_cast<bool>(data->num_outputs)))
    {
        return fail();
    }
    SResource& item = crtcs[ordinal];
    if (checking && (item.mode != data->mode))
    {
        return Step::topology_changed;
    }
    if (data->mode)
    {
        const unsigned rotation = data->rotation & 15u;
        if (!rotation || (rotation & (rotation - 1u)) || !data->width || !data->height)
        {
            return fail();
        }
        const auto* const active = mode(data->mode);
        if (!active) return Step::topology_changed;
        if (!active->width || !active->height)
        {
            return fail();
        }
        const auto* const ids = xcb_randr_get_crtc_info_outputs(data);
        for (unsigned i = 0u; i < data->num_outputs; ++i)
        {
            SResource* const output = find(outputs, ids[i]);
            if (!output || (checking ? (output->attached != item.xid) : (output->attached != 0u)))
            {
                return Step::topology_changed;
            }
            output->attached = checking ? 0u : item.xid;
        }
        const PlatformRect rect{ data->x, data->y, data->width, data->height };
        if (checking)
        {
            const auto& prior = r.sources[item.id - 1u].desktop.rectangle;
            if ((item.rotation != data->rotation) || (item.count != data->num_outputs) ||
                std::memcmp(&rect, &prior, sizeof(rect)))
            {
                return Step::topology_changed;
            }
            if (q(r.sources[item.id - 1u].transform.query_id).status == Status::success)
            {
                return next(Op::transform, item.xid);
            }
        }
        else
        {
            item.mode = data->mode;
            item.count = data->num_outputs;
            item.rotation = data->rotation;
            PlatformDisplaySource source{};
            source.id = item.id = static_cast<std::uint32_t>(r.sources.size()) + 1u;
            source.adapter_id = owner(item);
            source.active = source.desktop_attached = PlatformTruth::yes;
            source.topology_query_id = source.desktop.query_id = query(Query::source_identity, Subject::source, item.id);
            charge(source.topology_query_id);
            source.desktop.applicable_fields = source.desktop.expected_fields = source.desktop.known_fields = PlatformDesktopFields::rectangle;
            source.desktop.rectangle = rect;
            source.transform.reflect_x = truth(data->rotation & XCB_RANDR_ROTATION_REFLECT_X);
            source.transform.reflect_y = truth(data->rotation & XCB_RANDR_ROTATION_REFLECT_Y);
            source.transform.query_id = query(Query::source_transform, Subject::source, item.id);
            if (!source.topology_query_id || !source.transform.query_id ||
                !identity(source.identities, Identity::randr_crtc, item.xid, source.topology_query_id) || !r.sources.push_back(source))
            {
                return fail(EReason::allocation_failed);
            }
            return next(Op::transform, item.xid);
        }
    }
    ++ordinal;
    return next_crtc();
}

Step SRandR::transform(const SX11Reply& reply) noexcept
{
    PlatformTransform& prior = r.sources[crtcs[ordinal].id - 1u].transform;
    charge(prior.query_id);
    PlatformTransform matrix{};
    matrix.query_id = prior.query_id;
    matrix.reflect_x = prior.reflect_x;
    matrix.reflect_y = prior.reflect_y;
    const auto* const data = fixed<xcb_randr_get_crtc_transform_reply_t>(reply);
    if (!data || (reply.size != (sizeof(*data) + padded(data->pending_len) + padded(data->current_len) +
        ((data->pending_nparams + data->current_nparams) * sizeof(std::int32_t)))))
    {
        limit(matrix.query_id, Status::failed, Reason::native_failure, reply.error);
    }
    else
    {
        const auto& m = data->current_transform;
        matrix.m00 = m.matrix11;
        matrix.m01 = m.matrix12;
        matrix.m02 = m.matrix13;
        matrix.m10 = m.matrix21;
        matrix.m11 = m.matrix22;
        matrix.m12 = m.matrix23;
        matrix.m20 = m.matrix31;
        matrix.m21 = m.matrix32;
        matrix.m22 = m.matrix33;
        if (checking && std::memcmp(&matrix, &prior, sizeof(matrix)))
        {
            return Step::topology_changed;
        }
    }
    prior = matrix;
    ++ordinal;
    return next_crtc();
}

Step SRandR::selection(const SX11Reply& reply) noexcept
{
    charge(h.primary_query_id);
    const auto* const data = fixed<xcb_randr_get_output_primary_reply_t>(reply);
    if (!data || (reply.size != 32u))
    {
        limit(h.primary_query_id, Status::failed, Reason::native_failure, reply.error);
        for (std::size_t i = 0u; i < r.displays.size(); ++i) r.displays[i].primary = PlatformTruth::unknown;
    }
    else if (data->output && !find(outputs, data->output))
    {
        return Step::topology_changed;
    }
    else if (!checking) primary = data->output;
    else if ((q(h.primary_query_id).status == Status::success) && (primary != data->output))
    {
        return Step::topology_changed;
    }
    return next_output();
}

Step SRandR::next_output() noexcept
{
    if (ordinal < outputs.size())
    {
        return next(Op::output, outputs[ordinal].xid);
    }
    ordinal = 0u;
    if (q(h.monitor_query_id).status == Status::success)
    {
        return next(Op::monitors);
    }
    return complete_pass();
}

Step SRandR::output(const SX11Reply& reply) noexcept
{
    charge(h.inventory_query_id);
    if (reply.error)
    {
        return core_error(reply, XCB_RANDR_BAD_OUTPUT);
    }
    const auto* const data = fixed<xcb_randr_get_output_info_reply_t>(reply);
    if (!data) return fail();
    if ((data->status == XCB_RANDR_SET_CONFIG_INVALID_CONFIG_TIME) || (data->status == XCB_RANDR_SET_CONFIG_INVALID_TIME))
    {
        return Step::topology_changed;
    }
    if (data->status) return fail(EReason::native_failure);
    const std::size_t ids = data->num_crtcs + data->num_modes + data->num_clones;
    if (reply.size != (sizeof(*data) + (ids * sizeof(std::uint32_t)) + padded(data->name_len)))
    {
        return fail();
    }
    SResource& item = outputs[ordinal];
    if (checking)
    {
        if ((item.crtc != data->crtc) || (item.connection != data->connection) || item.attached)
        {
            return Step::topology_changed;
        }
    }
    else
    {
        if (data->crtc != item.attached)
        {
            return Step::topology_changed;
        }
        item.crtc = data->crtc;
        item.connection = data->connection;
    }
    if (data->connection > XCB_RANDR_CONNECTION_UNKNOWN)
    {
        return fail();
    }
    if (!data->crtc && (data->connection != XCB_RANDR_CONNECTION_CONNECTED))
    {
        ++ordinal;
        return next_output();
    }
    if ((data->num_modes > limits.modes_per_scope) ||
        (!checking && (data->num_modes > (limits.total_mode_rows - s.raw_modes))))
    {
        return fail(EReason::limit_exceeded);
    }
    const SResource* const source = find(crtcs, data->crtc);
    if (data->crtc && (!source || !source->id))
    {
        return Step::topology_changed;
    }
    const auto* const ids_list = xcb_randr_get_output_info_modes(data);
    TPodVector<SModeLink> current;
    bool usable = data->num_preferred <= data->num_modes;
    std::uint32_t active{};
    for (std::uint32_t i = 0u; i < data->num_modes; ++i)
    {
        const auto* const value = mode(ids_list[i]);
        if (!value) return Step::topology_changed;
        usable &= value->width && value->height;
        if (source && (value->id == source->mode)) active = i + 1u;
        if (!current.push_back({ value->id, (i < data->num_preferred) }))
        {
            return fail(EReason::allocation_failed);
        }
    }
    if (source && !active)
    {
        return Step::topology_changed;
    }
    if (current.size())
    {
        std::sort(current.data(), (current.data() + current.size()), [](const SModeLink& a, const SModeLink& b) noexcept
        {
            return (a.id == b.id) ? (a.preferred < b.preferred) : (a.id < b.id);
        });
    }
    if (checking)
    {
        if (current.size() != item.count)
        {
            return Step::topology_changed;
        }
        for (std::size_t i = 0u; i < current.size(); ++i)
        {
            const auto& prior = links[item.first + i];
            if ((prior.id != current[i].id) || (prior.preferred != current[i].preferred))
            {
                return Step::topology_changed;
            }
        }
        ++ordinal;
        return next_output();
    }
    item.first = static_cast<std::uint32_t>(links.size());
    item.count = data->num_modes;
    s.raw_modes += item.count;
    if (item.count && !links.push_back(current.data(), item.count))
    {
        return fail(EReason::allocation_failed);
    }
    PlatformDisplay display{};
    display.id = item.id = static_cast<std::uint32_t>(r.displays.size()) + 1u;
    display.adapter_id = owner(item);
    display.active = truth(source != nullptr);
    if (data->connection != XCB_RANDR_CONNECTION_UNKNOWN)
    {
        display.available = truth(data->connection == XCB_RANDR_CONNECTION_CONNECTED);
    }
    if (q(h.primary_query_id).status == Status::success) display.primary = truth(item.xid == primary);
    display.millimetres = { data->mm_width, data->mm_height };
    display.label_query_id = display.state_query_id = query(Query::display_identity, Subject::display, item.id, item.count);
    charge(display.state_query_id);
    display.connection_query_id = display.properties_query_id = query(Query::output_properties, Subject::display, item.id);
    if (!display.state_query_id || !display.properties_query_id ||
        !label(display.label, xcb_randr_get_output_info_name(data), data->name_len, display.label_query_id))
    {
        return fail(EReason::allocation_failed);
    }
    if (source)
    {
        // The signal is a CRTC observation even if the catalogue cannot be used.
        const PlatformDisplayModeValue signal = translate(*mode(source->mode));
        PlatformDisplayPath path{};
        path.id = static_cast<std::uint32_t>(r.paths.size()) + 1u;
        path.source_id = source->id;
        path.display_id = item.id;
        path.query_id = path.signal.query_id = r.sources[source->id - 1u].topology_query_id;
        path.signal.extent = signal.extent;
        path.signal.physical_refresh = signal.refresh;
        path.signal.scan = signal.scan;
        path.signal.timing = signal.timing;
        path.signal.applicable_fields = reports::randr_signal_fields;
        path.signal.expected_fields = reports::randr_signal_expected(signal.timing);
        path.signal.known_fields = reports::randr_signal_fields;
        if (signal.timing != PlatformTiming::derived) path.signal.known_fields &= ~PlatformSignalFields::physical_refresh;
        if (signal.timing == PlatformTiming::unusable) limit(path.query_id, Status::success, Reason::value_not_reported);
        const unsigned rotation = source->rotation & 15u;
        const PlatformRotation value = (rotation == 1u) ? PlatformRotation::identity :
            ((rotation == 2u) ? PlatformRotation::counterclockwise_90 :
            ((rotation == 4u) ? PlatformRotation::counterclockwise_180 : PlatformRotation::counterclockwise_270));
        path.signal.rotation = { value, rotation };
        display.estimated_millidpi = { reports::estimated_millidpi(signal.extent.width, data->mm_width),
            reports::estimated_millidpi(signal.extent.height, data->mm_height) };
        if (!r.paths.push_back(path))
        {
            return fail(EReason::allocation_failed);
        }
    }
    PlatformModeCatalogue list{};
    list.id = list.display_id = item.id;
    list.adapter_id = display.adapter_id;
    list.scope = PlatformModeScope::display;
    list.identities = absent;
    list.applicable_fields = list.expected_fields = reports::randr_mode_fields;
    if (usable)
    {
        list.query_id = display.state_query_id;
        list.active_ordinal = active;
        list.modes = span(item.count, r.modes.size());
        list.preferred = span(data->num_preferred, r.preferred.size());
        for (std::uint32_t i = 0u; i < item.count; ++i)
        {
            const PlatformDisplayModeValue value = translate(*mode(ids_list[i]));
            if (value.timing == PlatformTiming::unusable) limit(list.query_id, Status::success, Reason::value_not_reported);
            if (!r.modes.push_back(value) || ((i < data->num_preferred) && !r.preferred.push_back({ i + 1u })))
            {
                return fail(EReason::allocation_failed);
            }
        }
    }
    else
    {
        list.modes = list.preferred = absent;
        list.query_id = query(Query::mode_catalogue, Subject::display, item.id);
        if (!list.query_id)
        {
            return fail(EReason::allocation_failed);
        }
        limit(display.state_query_id, Status::success, Reason::value_not_reported);
        limit(list.query_id, Status::blocked, Reason::dependency_missing);
        q(list.query_id).blocked_by_query_id = display.state_query_id;
    }
    if (!r.displays.push_back(display) || !r.catalogues.push_back(list))
    {
        return fail(EReason::allocation_failed);
    }
    return next(Op::non_desktop_atom, item.xid);
}

static PlatformConnection connector(const char* const name, const std::size_t length) noexcept
{
    const auto matches = [&](const char* const expected) noexcept
    {
        return (length == std::strlen(expected)) && !std::memcmp(name, expected, length);
    };
    if (matches("HDMI") || matches("HDMI-A") || matches("HDMI-B"))
    {
        return PlatformConnection::hdmi;
    }
    if (matches("DisplayPort") || matches("DP"))
    {
        return PlatformConnection::displayport;
    }
    if (matches("eDP") || matches("LVDS") || matches("DSI"))
    {
        return PlatformConnection::internal;
    }
    if (matches("DVI-I") || matches("DVI-D") || matches("DVI-A") || matches("DVI"))
    {
        return PlatformConnection::dvi;
    }
    if (matches("VGA")) return PlatformConnection::vga;
    return PlatformConnection::unknown;
}

Step SRandR::property(const SX11Reply& reply) noexcept
{
    PlatformDisplay& display = r.displays.last();
    const std::uint32_t id = display.properties_query_id;
    charge(id);
    if (x.query != Op::non_desktop_atom) ++q(id).call_count;
    const bool non_desktop = (x.query == Op::non_desktop_atom) || (x.query == Op::non_desktop);
    bool valid{};
    if ((x.query == Op::non_desktop_atom) || (x.query == Op::connector_atom))
    {
        const auto* const atom = fixed<xcb_intern_atom_reply_t>(reply);
        valid = atom && (reply.size == 32u);
        if (valid && atom->atom)
        {
            x.atom = atom->atom;
            return next((non_desktop ? Op::non_desktop : Op::connector), x.target);
        }
    }
    else if (x.query == Op::connector_name)
    {
        const auto* const name = fixed<xcb_get_atom_name_reply_t>(reply);
        valid = name && (reply.size == (32u + padded(name->name_len)));
        if (valid) display.connection.value = connector(xcb_get_atom_name_name(name), name->name_len);
    }
    else
    {
        const auto* const data = fixed<xcb_randr_get_output_property_reply_t>(reply);
        valid = data && !data->type && !data->num_items && !data->bytes_after && (reply.size == 32u);
        if (data && (reply.size == 36u) && (data->format == 32u) && (data->num_items == 1u) && !data->bytes_after)
        {
            std::uint32_t value{};
            std::memcpy(&value, xcb_randr_get_output_property_data(data), sizeof(value));
            if (non_desktop && (data->type == XCB_ATOM_INTEGER) && (value <= 1u))
            {
                display.non_desktop = truth(value != 0u);
                valid = true;
            }
            if (!non_desktop && (data->type == XCB_ATOM_ATOM) && value)
            {
                x.atom = value;
                return next(Op::connector_name, x.target);
            }
        }
    }
    if (!valid) limit(id, Status::failed, Reason::native_failure, reply.error);
    if (non_desktop)
    {
        return next(Op::connector_atom, x.target);
    }
    if ((display.non_desktop != PlatformTruth::unknown) || (display.connection.value != PlatformConnection::unknown))
    {
        q(id).status = Status::success;
    }
    if (display.adapter_id)
    {
        for (std::size_t i = 0u; i < providers.size(); ++i)
        {
            const SResource& provider = providers[i];
            if ((provider.id == display.adapter_id) && provider.device.primary.major_number)
            {
                outputs[ordinal].device = provider.device;
                return next(Op::connector_id_atom, x.target);
            }
        }
    }
    ++ordinal;
    return next_output();
}

Step SRandR::connector_property(const SX11Reply& reply) noexcept
{
    const PlatformDisplay& display = r.displays.last();
    const std::uint32_t id = display.properties_query_id;
    charge(id);
    ++q(id).call_count;
    bool valid{};
    if (x.query == Op::connector_id_atom)
    {
        const auto* const atom = fixed<xcb_intern_atom_reply_t>(reply);
        valid = atom && (reply.size == 32u);
        if (valid && atom->atom)
        {
            x.atom = atom->atom;
            return next(Op::connector_id, x.target);
        }
    }
    else
    {
        const auto* const data = fixed<xcb_randr_get_output_property_reply_t>(reply);
        valid = data && !data->type && !data->num_items && !data->bytes_after && (reply.size == 32u);
        if (data && (reply.size == 36u) && (data->format == 32u) && (data->num_items == 1u) && !data->bytes_after &&
            ((data->type == XCB_ATOM_INTEGER) || (data->type == XCB_ATOM_CARDINAL)))
        {
            SResource& item = outputs[ordinal];
            std::memcpy(&item.connector_id, xcb_randr_get_output_property_data(data), sizeof(item.connector_id));
            if (item.connector_id)
            {
                // A successful ID can coexist with another failed property.
                // Preserve that error without losing the independently read ID.
                q(id).status = Status::success;
                x.device = item.device;
                x.connector_id = item.connector_id;
                return next(Op::device_connector, item.xid);
            }
        }
    }
    if (!valid) limit(id, q(id).status, Reason::native_failure, reply.error);
    ++ordinal;
    return next_output();
}

Step SRandR::device_connector(const SX11Reply& reply) noexcept
{
    SResource& item = outputs[ordinal];
    const std::uint32_t id = query(Query::device_identity, Subject::display, item.id);
    if (!id) return fail(EReason::allocation_failed);
    item.connector_query = id;
    charge(id);
    q(id).api = PlatformQueryApi::linux_sysfs;
    const SDrmConnector& observed = reply.connector;
    if (observed.error) device_error(id, observed.error);
    else if (observed.id != item.connector_id) limit(id, Status::failed, Reason::identity_ambiguous);
    else
    {
        const auto* const end = static_cast<const char*>(std::memchr(observed.type, 0, sizeof(observed.type)));
        if (end) item.connector_type = connector(observed.type, (end - observed.type));
        const PlatformConnection reported = r.displays.last().connection.value;
        if ((reported != PlatformConnection::unknown) && (item.connector_type != PlatformConnection::unknown) &&
            (reported != item.connector_type))
        {
            limit(id, Status::failed, Reason::identity_ambiguous);
        }
    }
    ++ordinal;
    return next_output();
}

Step SRandR::monitors(const SX11Reply& reply) noexcept
{
    charge(h.monitor_query_id);
    const auto unavailable = [&]() noexcept
    {
        limit(h.monitor_query_id, Status::failed, Reason::native_failure, reply.error);
        q(h.monitor_query_id).returned_count = 0u;
        r.monitors.clear();
        r.members.clear();
        return complete_pass();
    };
    const auto* const data = fixed<xcb_randr_get_monitors_reply_t>(reply);
    if (!data) return unavailable();
    if ((data->nMonitors > limits.monitor_records) || (data->nOutputs > (limits.monitor_records * limits.outputs)))
    {
        return fail(EReason::limit_exceeded);
    }
    using Monitor = xcb_randr_monitor_info_t;
    if (reply.size != (32u + (data->nMonitors * sizeof(Monitor)) + (data->nOutputs * sizeof(std::uint32_t))))
    {
        return unavailable();
    }
    if (checking && (data->nMonitors != r.monitors.size()))
    {
        return Step::topology_changed;
    }
    bool seen[limits.monitor_records]{};
    bool selected{};
    std::size_t offset = 32u;
    const auto* const bytes = static_cast<const std::uint8_t*>(reply.data);
    for (std::uint32_t i = 0u; i < data->nMonitors; ++i)
    {
        if ((offset + sizeof(Monitor)) > reply.size)
        {
            return unavailable();
        }
        const auto& item = *reinterpret_cast<const Monitor*>(bytes + offset);
        offset += sizeof(Monitor);
        if ((item.nOutput > outputs.size()) || ((offset + (item.nOutput * sizeof(std::uint32_t))) > reply.size) ||
            !item.name || !item.width || !item.height || (item.primary > 1u) || (item.automatic > 1u) || (selected && item.primary))
        {
            return unavailable();
        }
        selected |= item.primary != 0u;
        std::size_t index{};
        while ((index < monitor_names.size()) && (monitor_names[index] != item.name)) ++index;
        if (checking && (index == monitor_names.size()))
        {
            return Step::topology_changed;
        }
        if (seen[index]) return unavailable();
        seen[index] = true;
        std::uint32_t ids[limits.outputs]{};
        for (std::uint32_t n = 0u; n < item.nOutput; ++n)
        {
            const auto* const output = find(outputs, *reinterpret_cast<const std::uint32_t*>(bytes + offset));
            offset += sizeof(std::uint32_t);
            if (!output || !output->id)
            {
                return unavailable();
            }
            ids[n] = output->id;
        }
        std::sort(ids, (ids + item.nOutput));
        PlatformLogicalMonitor row{};
        row.id = i + 1u;
        row.name = { -1 };
        row.primary = truth(item.primary);
        row.automatic = truth(item.automatic);
        row.rectangle = { item.x, item.y, item.width, item.height };
        row.millimetres = { item.width_in_millimeters, item.height_in_millimeters };
        row.members = span(item.nOutput, r.members.size());
        row.query_id = h.monitor_query_id;
        if (checking)
        {
            const auto& prior = r.monitors[index];
            if ((prior.primary != row.primary) || (prior.automatic != row.automatic) ||
                (prior.members.count != item.nOutput) || std::memcmp(&prior.rectangle, &row.rectangle, sizeof(row.rectangle)) ||
                std::memcmp(&prior.millimetres, &row.millimetres, sizeof(row.millimetres)))
            {
                return Step::topology_changed;
            }
        }
        else if (!monitor_names.push_back(item.name) || !r.monitors.push_back(row))
        {
            return fail(EReason::allocation_failed);
        }
        for (std::uint32_t n = 0u; n < item.nOutput; ++n)
        {
            if (n && (ids[n] == ids[n - 1u]))
            {
                return unavailable();
            }
            if (checking)
            {
                if (r.members[r.monitors[index].members.first + n].display_id != ids[n])
                {
                    return Step::topology_changed;
                }
            }
            else if (!r.members.push_back({ ids[n] }))
            {
                return fail(EReason::allocation_failed);
            }
        }
    }
    if (offset != reply.size) return unavailable();
    q(h.monitor_query_id).returned_count = data->nMonitors;
    if (!checking && monitor_names.size())
    {
        x.atom = monitor_names[0];
        return next(Op::monitor_name);
    }
    return complete_pass();
}

Step SRandR::monitor_name(const SX11Reply& reply) noexcept
{
    charge(h.monitor_query_id);
    ++q(h.monitor_query_id).call_count;
    const auto* const name = fixed<xcb_get_atom_name_reply_t>(reply);
    if (!name || (reply.size != (32u + padded(name->name_len))))
    {
        limit(h.monitor_query_id, Status::success, Reason::native_failure, reply.error);
    }
    else if (!label(r.monitors[ordinal].name, reinterpret_cast<const std::uint8_t*>(xcb_get_atom_name_name(name)),
        name->name_len, h.monitor_query_id))
    {
        return fail(EReason::allocation_failed);
    }
    if (++ordinal < monitor_names.size())
    {
        x.atom = monitor_names[ordinal];
        return next(Op::monitor_name);
    }
    return complete_pass();
}

Step SRandR::complete_pass() noexcept
{
    if (checking) return finish();
    checking = true;
    check_start = s.native_calls;
    return next(Op::resources);
}

Step consume_randr(SReportSession& session, const SX11Reply& reply) noexcept
{
    SRandR& state = *session.x11->topology;
    switch (state.x.query)
    {
        case Op::resources:
        {
            if (reply.error)
            {
                session.failure = { reports::EStage::capture, EReason::native_failure, reports::EErrorDomain::x11, reply.error };
                return Step::failed;
            }
            return state.resources(reply);
        }
        case Op::providers:
        {
            return state.provider_list(reply);
        }
        case Op::provider:
        {
            return state.provider(reply);
        }
        case Op::open_provider:
        {
            return state.open_provider(reply);
        }
        case Op::device_nodes:
        {
            return state.device_nodes(reply);
        }
        case Op::connector_id_atom:
        case Op::connector_id:
        {
            return state.connector_property(reply);
        }
        case Op::device_connector:
        {
            return state.device_connector(reply);
        }
        case Op::crtc:
        {
            return state.crtc(reply);
        }
        case Op::transform:
        {
            return state.transform(reply);
        }
        case Op::primary:
        {
            return state.selection(reply);
        }
        case Op::output:
        {
            return state.output(reply);
        }
        case Op::non_desktop_atom:
        case Op::non_desktop:
        case Op::connector_atom:
        case Op::connector:
        case Op::connector_name:
        {
            return state.property(reply);
        }
        case Op::monitors:
        {
            return state.monitors(reply);
        }
        case Op::monitor_name:
        {
            return state.monitor_name(reply);
        }
        default:
        {
            return state.fail();
        }
    }
}

}   //  namespace platform::native
#endif
