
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

namespace platform::native
{

using reports::EErrorDomain;
using reports::EReason;

SX11Reply::~SX11Reply() noexcept
{
    if (release) release(data);
}

SX11Report::~SX11Report() noexcept
{
    if (connection) api.disconnect(*this);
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
        default:
        {
            return false;
        }
    }
    return state.sequence && (xcb_flush(connection) > 0);
}

static bool poll_reply(const SX11Report& state, SX11Reply& reply) noexcept
{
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
    else if (reply.data && (state.query == EX11Query::extensions))
    {
        const auto* const randr = xcb_get_extension_data(state.connection, &xcb_randr_id);
        const auto* const dri3 = xcb_get_extension_data(state.connection, &xcb_dri3_id);
        reply.randr = randr && randr->present;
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
    if (reply.error && (state.query != EX11Query::dri3_version))
    {
        return fail(session, EReason::native_failure, EErrorDomain::x11, reply.error);
    }
    if (!reply.error && !reply.data)
    {
        return fail(session, EReason::invalid_data);
    }
    switch (state.query)
    {
        case EX11Query::extensions:
        {
            state.has_dri3 = reply.dri3;
            state.query = reply.randr ? EX11Query::randr_version : EX11Query::ready;
            break;
        }
        case EX11Query::randr_version:
        {
            const auto& version = *static_cast<const xcb_randr_query_version_reply_t*>(reply.data);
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

EReportStep x11_capabilities(SReportSession& session, const SX11ReportApi& api) noexcept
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
    const EReportStep result = exchange(session, state);
    if ((session.clock.read(end).code != EWaitError::none) || (end < start))
    {
        return fail(session, EReason::clock_failed);
    }
    session.maximum_call_ns = std::max(session.maximum_call_ns, (end - start));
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

}   //  namespace platform::native
#endif
