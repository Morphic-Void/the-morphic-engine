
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
#include <cstdlib>
#include <cstring>
#include <xcb/randr.h>
#include <xcb/dri3.h>
#include <chrono>
#include <thread>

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
            const EReportStep step = x11_capabilities(session, input.api());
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

static void native_session(tests::TTestContext& tests)
{
    const char* const display = std::getenv("DISPLAY");
    if (!display || !*display)
    {
        SReportSession session;
        TEST_EXPECT(tests, ((x11_capabilities(session, x11_report_api()) == EReportStep::failed) &&
            (session.failure.domain == EErrorDomain::xcb) && (session.failure.native_error == XCB_CONN_CLOSED_PARSE_ERR) &&
            !session.native_calls));
    }
    else if (std::getenv("MORPHIC_TEST_X11_REPORT"))
    {
        SReportSession session;
        for (unsigned turn = 0u; turn < 1000u; ++turn)
        {
            const EReportStep step = x11_capabilities(session, x11_report_api());
            if (step == EReportStep::failed) break;
            if (session.x11->query == EX11Query::ready)
            {
                break;
            }
            if (session.reply_check_ns)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                session.reply_check_ns = 0u;
            }
        }
        TEST_EXPECT(tests, (session.x11 && (session.x11->query == EX11Query::ready) &&
            session.x11->root && (session.failure.reason == EReason::none)));
    }
    SX11ReportApi invalid = x11_report_api();
    invalid.display = [](void* const) noexcept { return "invalid"; };
    SReportSession session;
    TEST_EXPECT(tests, ((x11_capabilities(session, invalid) == EReportStep::failed) &&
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
    native_session(tests);
}
#endif
