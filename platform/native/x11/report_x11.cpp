
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    report_x11.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    18 Dec 26
//
//  Negotiate X11 display reporting on the report worker's private connection.

#include "platform/platform_defines.hpp"
#if MV_PLATFORM_LINUX
#include "native/report.hpp"
#include "debug/macros.hpp"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <xcb/xcb.h>
#include <xcb/xcbext.h>
#include <xcb/randr.h>
#include <xcb/dri3.h>
#include <sys/socket.h>

namespace platform::native
{

using reports::EErrorDomain;
using reports::EReason;

SX11Reply::~SX11Reply() noexcept
{
    if (release) release(data);
}

static void open_display(SX11Report& state, const char* const name) noexcept
{
    int screen{};
    state.connection = xcb_connect(name, &screen);
    if (!state.connection || xcb_connection_has_error(state.connection) || (screen < 0))
    {
        return;
    }
    xcb_screen_iterator_t it = xcb_setup_roots_iterator(xcb_get_setup(state.connection));
    for (int i = 0; (i < screen) && it.rem; ++i) xcb_screen_next(&it);
    if (it.rem) state.root = it.data->root;
    sockaddr_storage peer{};
    socklen_t size = sizeof(peer);
    state.local = !getpeername(xcb_get_file_descriptor(state.connection), reinterpret_cast<sockaddr*>(&peer), &size) &&
        (peer.ss_family == AF_UNIX);
}

static bool send_query(SX11Report& state) noexcept
{
    xcb_connection_t* const connection = state.connection;
    switch (state.query)
    {
        case EX11Query::extensions:
        {
            // The later core reply fences both extension lookups. This keeps
            // XCB's first generated extension request from waiting for discovery.
            xcb_prefetch_extension_data(connection, &xcb_randr_id);
            xcb_prefetch_extension_data(connection, &xcb_dri3_id);
            state.sequence = xcb_get_input_focus(connection).sequence;
            break;
        }
        case EX11Query::randr_version:
        {
            state.sequence = xcb_randr_query_version(connection, 1u, 6u).sequence;
            break;
        }
        case EX11Query::dri3_version:
        {
            state.sequence = xcb_dri3_query_version(connection, 1u, 0u).sequence;
            break;
        }
        case EX11Query::resources:
        {
            state.sequence = xcb_randr_get_screen_resources_current(connection, state.root).sequence;
            break;
        }
        case EX11Query::providers:
        {
            state.sequence = xcb_randr_get_providers(connection, state.root).sequence;
            break;
        }
        case EX11Query::provider:
        {
            state.sequence = xcb_randr_get_provider_info(connection, state.target, state.config_timestamp).sequence;
            break;
        }
        case EX11Query::crtc:
        {
            state.sequence = xcb_randr_get_crtc_info(connection, state.target, state.config_timestamp).sequence;
            break;
        }
        case EX11Query::transform:
        {
            state.sequence = xcb_randr_get_crtc_transform(connection, state.target).sequence;
            break;
        }
        case EX11Query::primary:
        {
            state.sequence = xcb_randr_get_output_primary(connection, state.root).sequence;
            break;
        }
        case EX11Query::output:
        {
            state.sequence = xcb_randr_get_output_info(connection, state.target, state.config_timestamp).sequence;
            break;
        }
        case EX11Query::open_provider:
        {
            state.sequence = xcb_dri3_open(connection, state.root, state.target).sequence;
            break;
        }
        case EX11Query::device_nodes:
        case EX11Query::device_connector:
        {
            // Local observations run once on the worker, without a wire request.
            return true;
        }
        case EX11Query::connector_id_atom:
        {
            constexpr char name[] = "CONNECTOR_ID";
            state.sequence = xcb_intern_atom(connection, 1u, (sizeof(name) - 1u), name).sequence;
            break;
        }
        case EX11Query::non_desktop_atom:
        case EX11Query::connector_atom:
        {
            const char* const name = (state.query == EX11Query::non_desktop_atom) ? "non-desktop" : "ConnectorType";
            state.sequence = xcb_intern_atom(connection, 1u, static_cast<std::uint16_t>(std::strlen(name)), name).sequence;
            break;
        }
        case EX11Query::non_desktop:
        case EX11Query::connector_id:
        case EX11Query::connector:
        {
            state.sequence = xcb_randr_get_output_property(connection, state.target, state.atom, XCB_ATOM_ANY,
                0u, 1u, 0u, 0u).sequence;
            break;
        }
        case EX11Query::connector_name:
        case EX11Query::monitor_name:
        {
            state.sequence = xcb_get_atom_name(connection, state.atom).sequence;
            break;
        }
        case EX11Query::monitors:
        {
            state.sequence = xcb_randr_get_monitors(connection, state.root, 0u).sequence;
            break;
        }
        default:
        {
            return false;
        }
    }
    return state.sequence && (xcb_flush(connection) > 0);
}

static bool poll_reply(const SX11Report& state, SX11Reply& reply) noexcept
{
    if (state.query == EX11Query::device_nodes)
    {
        reply.device = inspect_device(state.device.opened);
        return true;
    }
    if (state.query == EX11Query::device_connector)
    {
        reply.connector = inspect_connector(state.device, state.connector_id);
        return true;
    }
    reply.release = &std::free;
    xcb_generic_error_t* error{};
    if (!xcb_poll_for_reply(state.connection, state.sequence, &reply.data, &error))
    {
        return false;
    }
    if (error)
    {
        reply.error = error->error_code;
        std::free(error);
    }
    if (reply.data)
    {
        const auto* const header = static_cast<const xcb_generic_reply_t*>(reply.data);
        reply.size = 32u + (static_cast<std::size_t>(header->length) << 2u);
    }
    // XCB owns the array storage, never the returned descriptors. Retire
    // every fd before any error, cancellation or reply validation can exit.
    if (reply.data && (state.query == EX11Query::open_provider))
    {
        auto* const opened = static_cast<xcb_dri3_open_reply_t*>(reply.data);
        reply.device = inspect_descriptors(xcb_dri3_open_reply_fds(state.connection, opened), opened->nfd);
    }
    if (reply.data && (state.query == EX11Query::extensions))
    {
        const auto* const randr = xcb_get_extension_data(state.connection, &xcb_randr_id);
        const auto* const dri3 = xcb_get_extension_data(state.connection, &xcb_dri3_id);
        reply.randr = randr && randr->present;
        if (reply.randr) reply.randr_error_base = randr->first_error;
        reply.dri3 = dri3 && dri3->present;
        if (!randr)
        {
            std::free(reply.data);
            reply.data = nullptr;
        }
    }
    return true;
}

const SX11ReportApi& x11_report_api() noexcept
{
    static constexpr SX11ReportApi api{
        nullptr, [](void* const) noexcept -> const char* { return std::getenv("DISPLAY"); },
        &open_display, [](const SX11Report& state) noexcept { return xcb_connection_has_error(state.connection); },
        &send_query, &poll_reply, [](const SX11Report& state) noexcept { xcb_disconnect(state.connection); }
    };
    return api;
}

static EReportStep fail(SReportSession& session, const EReason reason,
    const EErrorDomain domain = EErrorDomain::none, const std::uint32_t code = 0u) noexcept
{
    session.failure = { reports::EStage::capture, reason, domain, code };
    return EReportStep::failed;
}

static EReportStep connection_failure(SReportSession& session, const int error) noexcept
{
    return fail(session, ((error == XCB_CONN_CLOSED_MEM_INSUFFICIENT) ? EReason::allocation_failed : EReason::native_failure),
        EErrorDomain::xcb, static_cast<std::uint32_t>(error));
}

static EReportStep consume(SReportSession& session, SX11Report& state, const SX11Reply& reply) noexcept
{
    if (state.query > EX11Query::ready)
    {
        return consume_randr(session, reply);
    }
    if (reply.error && (state.query != EX11Query::dri3_version))
    {
        return fail(session, EReason::native_failure, EErrorDomain::x11, reply.error);
    }
    if (!reply.error && (!reply.data || (reply.size != 32u)))
    {
        return fail(session, EReason::invalid_data);
    }
    switch (state.query)
    {
        case EX11Query::extensions:
        {
            state.randr_error_base = reply.randr_error_base;
            state.has_dri3 = reply.dri3;
            state.query = reply.randr ? EX11Query::randr_version : EX11Query::ready;
            break;
        }
        case EX11Query::randr_version:
        {
            const auto& version = *static_cast<const xcb_randr_query_version_reply_t*>(reply.data);
            if ((version.major_version != 1u) || (version.minor_version > 6u))
            {
                return fail(session, EReason::invalid_data);
            }
            state.randr = { version.major_version, version.minor_version };
            state.query = (state.has_dri3 && state.randr.supports(4u)) ? EX11Query::dri3_version : EX11Query::ready;
            break;
        }
        case EX11Query::dri3_version:
        {
            state.dri3_error = reply.error;
            if (!reply.error)
            {
                const auto& version = *static_cast<const xcb_dri3_query_version_reply_t*>(reply.data);
                state.dri3 = { version.major_version, version.minor_version };
            }
            state.query = EX11Query::ready;
            break;
        }
        default:
        {
            return fail(session, EReason::invalid_data);
        }
    }
    return EReportStep::more;
}

static EReportStep exchange(SReportSession& session, SX11Report& state) noexcept
{
    const SX11ReportApi& api = state.api;
    if (!state.pending)
    {
        const std::uint32_t calls = (state.query == EX11Query::extensions) ? 3u : 1u;
        if (session.native_calls > (reports::k_native_limits.native_calls - calls))
        {
            return fail(session, EReason::limit_exceeded);
        }
        if (state.query == EX11Query::connect)
        {
            if (!session.display.size())
            {
                const char* const name = api.display(api.context);
                if (!name || !*name)
                {
                    return connection_failure(session, XCB_CONN_CLOSED_PARSE_ERR);
                }
                if (!session.display.push_back(name, (std::strlen(name) + 1u)))
                {
                    return fail(session, EReason::allocation_failed);
                }
            }
            state.initial_calls = session.native_calls;
            ++session.native_calls;
            api.connect(state, session.display.data());
            if (!state.connection)
            {
                return fail(session, EReason::allocation_failed);
            }
            if (const int error = api.error(state))
            {
                return connection_failure(session, error);
            }
            if (!state.root)
            {
                return connection_failure(session, XCB_CONN_CLOSED_INVALID_SCREEN);
            }
            state.query = EX11Query::extensions;
            return EReportStep::more;
        }
        session.native_calls += calls;
        if (!api.send(state))
        {
            const int error = api.error(state);
            return connection_failure(session, (error ? error : XCB_CONN_ERROR));
        }
        state.pending = true;
    }
    // A read can queue more input inside XCB. Recheck once before parking,
    // without reissuing the request or charging a poll as a new observation.
    SX11Reply reply;
    for (unsigned pass = 0u; pass < 2u; ++pass)
    {
        const bool ready = api.poll(state, reply);
        if (const int error = api.error(state))
        {
            return connection_failure(session, error);
        }
        if (ready)
        {
            state.pending = false;
            return consume(session, state, reply);
        }
    }
    return EReportStep::more;
}

static EReportStep exchange_step(SReportSession& session, const SX11ReportApi& api) noexcept
{
    if (!session.x11 && !session.x11.emplace(api))
    {
        return fail(session, EReason::allocation_failed);
    }
    SX11Report& state = *session.x11;
    if (state.query == EX11Query::ready)
    {
        return fail(session, EReason::invalid_data);
    }
    using platform::threading::EWaitError;
    std::uint64_t start{}, end{};
    if (session.clock.read(start).code != EWaitError::none)
    {
        return fail(session, EReason::clock_failed);
    }
    if (!state.pending) state.request_start_ns = start;
    const EReportStep result = exchange(session, state);
    if ((session.clock.read(end).code != EWaitError::none) || (end < start))
    {
        return fail(session, EReason::clock_failed);
    }
    session.maximum_call_ns = std::max(session.maximum_call_ns, (end - start));
    // Charge the request once on completion, including time parked for
    // the reply. Repeated polls never restart its observation interval.
    if (!state.pending && (end >= state.request_start_ns))
    {
        const std::uint64_t elapsed = end - state.request_start_ns;
        if (state.timed_query) session.candidate.queries[state.timed_query - 1u].elapsed_ns += elapsed;
        else state.setup_ns += elapsed;
    }
    if (result == EReportStep::failed)
    {
        MV_LOG(info, "X11 report query {} calls {} domain {} error {}", static_cast<unsigned>(state.query),
            session.native_calls, static_cast<unsigned>(session.failure.domain), session.failure.native_error);
    }
    else if (state.pending)
    {
        constexpr std::uint64_t delay = 1000000u;
        if (end > (UINT64_MAX - delay))
        {
            return fail(session, EReason::clock_failed);
        }
        session.reply_check_ns = end + delay;
    }
    return result;
}

EReportStep x11_report_step(SReportSession& session, const SX11ReportApi& api) noexcept
{
    const EReportStep step = (session.x11 && (session.x11->query == EX11Query::ready)) ?
        begin_randr(session) : exchange_step(session, api);
    if (step == EReportStep::finished)
    {
        session.x11.reset();
        if (session.clock.read(session.candidate.header.capture_end_ns).code != platform::threading::EWaitError::none)
        {
            return fail(session, EReason::clock_failed);
        }
    }
    return step;
}

const SReportAdapter& report_adapter() noexcept
{
    static constexpr SReportAdapter adapter{ [](SReportSession& session) noexcept
    {
        return x11_report_step(session, x11_report_api());
    } };
    return adapter;
}

}   //  namespace platform::native
#endif
