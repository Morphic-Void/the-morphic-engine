
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    xcb_cases.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    18 Dec 26
//
//  Verify Rendering's private connection against a disposable X server.

#include "platform/platform_defines.hpp"

#if MV_PLATFORM_LINUX
#include "tests/vulkan_audit/controlled.hpp"
#include "platform/threading/awake_clock.hpp"
#include <cstdlib>
#include <cstdio>
#include <xcb/xcb.h>
#include <chrono>
#include <thread>

namespace rendering::vulkan
{

struct SXcbWindowTestAccess
{
    static void prepare(CWindowSession& window, const platform::windows::SWindowViewV1& view)
    {
        window.m_active = window.m_open_sent = window.m_open_complete = window.m_terminal = window.m_ready_complete = true;
        window.m_snapshot.presentation_revision = 1u;
        window.m_provider = { 7u };
        window.m_window = { 9u };
        window.m_view = &view;
    }

    static void check(tests::TTestContext& test, const platform::windows::SWindowViewV1& view, const EDeviceOutcome expected)
    {
        CWindowSession window;
        prepare(window, view);
        bool verified{};
        for (unsigned turn = 0u; !verified && !window.closing() && (turn < 100u); ++turn)
        {
            bool more{};
            verified = window.verify_client(more);
            if (!verified && !window.closing() && !more)
            {
                TEST_EXPECT(test, window.next_wake() <= 1000000u);
                std::this_thread::sleep_for(std::chrono::milliseconds{ 1 });
            }
        }
        TEST_EXPECT(test, (window.outcome() == expected) && (verified == (expected == EDeviceOutcome::success)));
        TEST_EXPECT(test, (window.native_pending() == (expected != EDeviceOutcome::invalid_request)) && !window.surface());
        window.close();
        bool continuation{};
        rendering::CPlatformDependency dependency;
        TEST_EXPECT(test, window.progress({}, dependency, continuation));
        TEST_EXPECT(test, window.m_active == window.native_pending());
        TEST_EXPECT(test, window.retire_surface() && !window.native_pending());
        TEST_EXPECT(test, window.progress({}, dependency, continuation) && !window.pending());
    }

    static bool synchronise(xcb_connection_t* const connection)
    {
        // Test only. Force XCB to buffer all preceding replies before production polls.
        xcb_get_input_focus_reply_t* const reply = xcb_get_input_focus_reply(connection, xcb_get_input_focus(connection), nullptr);
        if (!reply) return false;
        std::free(reply);
        return true;
    }

    static bool server(const char* const command)
    {
        std::puts(command);
        std::fflush(stdout);
        return std::getchar() == '!';
    }

    static void lost(tests::TTestContext& test, const platform::windows::SWindowViewV1& view)
    {
        CWindowSession window;
        prepare(window, view);
        bool more{};
        TEST_EXPECT(test, !window.verify_client(more) && more && window.native_pending());
        TEST_EXPECT(test, synchronise(window.m_xcb.connection));
        TEST_EXPECT(test, !window.verify_client(more) || (window.m_xcb.step == CWindowSession::EXcbStep::verified));
        TEST_EXPECT(test, synchronise(window.m_xcb.connection));
        window.m_xcb.deadline = 1u;
        TEST_EXPECT(test, window.verify_client(more));
        TEST_EXPECT(test, server("disconnect"));
        TEST_EXPECT(test, window.refresh(more) && window.closing() && window.native_pending() &&
            (window.outcome() == EDeviceOutcome::query_failed));
        TEST_EXPECT(test, window.retire_surface() && !window.native_pending());
    }

    static void delayed(tests::TTestContext& test, const platform::windows::SWindowViewV1& view, const bool cancel)
    {
        COwnerPeer peer{ native_loader() };
        CDeviceOwner owner{ peer };
        CWindowSession& window = owner.m_window;
        prepare(window, view);
        owner.m_phase = CDeviceOwner::EPhase::window;
        owner.m_operation = EControl::ensure;
        owner.m_provisional_window = true;
        owner.m_request.purposes = k_purpose_presentation;
        bool more{};
        TEST_EXPECT(test, owner.progress(more) && more && window.native_pending() && !window.surface());
        if (!window.native_pending()) return;
        TEST_EXPECT(test, synchronise(window.m_xcb.connection));
        const bool paused = server("pause");
        TEST_EXPECT(test, paused);
        if (!paused)
        {
            window.close();
            TEST_EXPECT(test, window.retire_surface());
            return;
        }
        more = false;
        std::uint64_t before{}, after{};
        TEST_EXPECT(test, platform::threading::query_awake_nanoseconds(before).code == platform::threading::EWaitError::none);
        TEST_EXPECT(test, owner.progress(more) && !more && owner.pending() && owner.retains_instance());
        TEST_EXPECT(test, platform::threading::query_awake_nanoseconds(after).code == platform::threading::EWaitError::none);
        TEST_EXPECT(test, (window.m_xcb.step == CWindowSession::EXcbStep::property) && (owner.next_wake() <= 1000000u));
        TEST_EXPECT(test, (window.m_xcb.deadline >= (before + 1000000u)) && (window.m_xcb.deadline <= (after + 1000000u)));

        // Keep every early callback independent of scheduler delays.
        constexpr std::uint64_t distant = UINT64_MAX - 1u;
        window.m_xcb.deadline = distant;
        constexpr unsigned early = 64u;
        for (unsigned turn = 0u; turn < early; ++turn)
        {
            bool work{};
            TEST_EXPECT(test, owner.progress(work) && !work);
            TEST_EXPECT(test, window.m_xcb.deadline == distant);
        }
        window.m_read_deadline = 1u;
        TEST_EXPECT(test, !owner.next_wake());
        window.m_read_deadline = UINT64_MAX;
        TEST_EXPECT(test, owner.next_wake() > 1000000u);
        window.m_xcb.deadline = 1u;
        TEST_EXPECT(test, !owner.next_wake() && owner.progress(more) && !more);
        TEST_EXPECT(test, (window.m_xcb.deadline > after) && (owner.next_wake() <= 1000000u));
        if (cancel)
        {
            window.m_xcb.deadline = distant;
            owner.cancel();
            TEST_EXPECT(test, owner.progress(more) && (owner.m_result.failure.outcome == EDeviceOutcome::cancelled));
            TEST_EXPECT(test, !window.native_pending() && !window.surface() && (owner.next_wake() == UINT64_MAX));
            TEST_EXPECT(test, server("resume"));
        }
        else
        {
            TEST_EXPECT(test, server("resume"));
            TEST_EXPECT(test, synchronise(window.m_xcb.connection));
            window.m_xcb.deadline = 1u;
            TEST_EXPECT(test, window.verify_client(more) && !more && (window.next_wake() == UINT64_MAX));
            window.close();
            TEST_EXPECT(test, owner.progress(more) && !window.native_pending());
        }
        std::printf("XCB buffered replies, early callbacks %u, cancellation %u\n", early, static_cast<unsigned>(cancel));
    }
};

}   //  namespace rendering::vulkan

namespace device_tests
{

void xcb_cases(tests::TTestContext& test)
{
    using namespace rendering::vulkan;
    using namespace platform::windows;
    const char* const display = std::getenv("MORPHIC_TEST_XCB_DISPLAY");
    TEST_EXPECT(test, display && *display);
    if (!display || !*display)
    {
        return;
    }
    int selected{};
    xcb_connection_t* const connection = xcb_connect(display, &selected);
    if (!connection || xcb_connection_has_error(connection))
    {
        TEST_EXPECT(test, false);
        if (connection) xcb_disconnect(connection);
        return;
    }
    const xcb_screen_t& screen = *xcb_setup_roots_iterator(xcb_get_setup(connection)).data;
    const xcb_window_t client = xcb_generate_id(connection);
    xcb_create_window(connection, XCB_COPY_FROM_PARENT, client, screen.root, 0, 0, 320u, 200u, 0u,
        XCB_WINDOW_CLASS_INPUT_OUTPUT, screen.root_visual, 0u, nullptr);
    constexpr char name[] = "_MORPHIC_WINDOW_ID";
    const auto cookie = xcb_intern_atom(connection, 0u, (sizeof(name) - 1u), name);
    xcb_intern_atom_reply_t* const atom = xcb_intern_atom_reply(connection, cookie, nullptr);
    if (!atom)
    {
        TEST_EXPECT(test, false);
        xcb_disconnect(connection);
        return;
    }
    const xcb_atom_t property = atom->atom;
    std::free(atom);
    CWindowPublication publication;
    SWindowViewV1 view;
    view.kind = ENativeWindow::x11;
    view.controller = 1u;
    view.provider = { 7u };
    view.window = { 9u };
    view.state = &publication;
    view.x11 = { display, static_cast<std::uint32_t>(std::strlen(display)), static_cast<unsigned>(selected),
        screen.root, client, screen.root_visual, { 0x12345678u, 0x80000000u, 0u, 0xffffffffu } };
    TEST_EXPECT(test, view.is_valid() && !setenv("DISPLAY", "invalid-display", 1));
    const auto check = [&](const SWindowViewV1& candidate, const EDeviceOutcome expected)
    {
        SXcbWindowTestAccess::check(test, candidate, expected);
    };
    check(view, EDeviceOutcome::query_failed);
    const std::uint32_t words[]{ view.x11.identity[0], view.x11.identity[1], view.x11.identity[2], view.x11.identity[3], 5u };
    for (unsigned i = 0u; i < 5u; ++i)
    {
        const xcb_atom_t type = (i == 0u) ? XCB_ATOM_STRING : XCB_ATOM_CARDINAL;
        const std::uint8_t format = (i == 1u) ? 8u : 32u;
        const std::uint32_t length = (i == 2u) ? 3u : ((i == 3u) ? 5u : 4u);
        xcb_change_property(connection, XCB_PROP_MODE_REPLACE, client, property, type, format, length, words);
        TEST_EXPECT(test, SXcbWindowTestAccess::synchronise(connection));
        check(view, ((i == 4u) ? EDeviceOutcome::success : EDeviceOutcome::query_failed));
    }
    for (unsigned word = 0u; word < 4u; ++word)
    {
        SWindowViewV1 changed = view;
        changed.x11.identity[word] ^= 1u;
        check(changed, EDeviceOutcome::query_failed);
    }
    for (unsigned i = 0u; i < 13u; ++i)
    {
        SWindowViewV1 changed = view;
        if (i == 0u) changed.kind = ENativeWindow::windows;
        if (i == 1u) changed.controller = 0u;
        if (i == 2u) ++changed.provider.value;
        if (i == 3u) ++changed.window.value;
        if (i == 4u) changed.creation.requested = changed.creation.established = EWindowMode::fullscreen_windowed;
        if (i == 5u) changed.native_window = 1u;
        if (i == 6u) ++changed.x11.length;
        if (i == 7u) changed.x11.client = 0u;
        if (i == 8u) ++changed.x11.screen;
        if (i == 9u) ++changed.x11.root;
        if (i == 10u) ++changed.x11.visual;
        if (i == 11u) changed.x11.client = xcb_generate_id(connection);
        if (i == 12u)
        {
            changed.x11.display = "invalid-display";
            changed.x11.length = sizeof("invalid-display") - 1u;
        }
        check(changed, ((i < 8u) ? EDeviceOutcome::invalid_request : EDeviceOutcome::query_failed));
    }
    SWindowViewV1 input = view;
    input.x11.client = xcb_generate_id(connection);
    xcb_create_window(connection, XCB_COPY_FROM_PARENT, input.x11.client, screen.root, 0, 0, 320u, 200u, 0u,
        XCB_WINDOW_CLASS_INPUT_ONLY, XCB_COPY_FROM_PARENT, 0u, nullptr);
    xcb_change_property(connection, XCB_PROP_MODE_REPLACE, input.x11.client, property, XCB_ATOM_CARDINAL, 32u, 4u, words);
    TEST_EXPECT(test, SXcbWindowTestAccess::synchronise(connection));
    check(input, EDeviceOutcome::query_failed);
    const std::uint32_t extent[]{ 640u, 480u };
    xcb_configure_window(connection, client, (XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT), extent);
    TEST_EXPECT(test, SXcbWindowTestAccess::synchronise(connection));
    check(view, EDeviceOutcome::success);
    SXcbWindowTestAccess::delayed(test, view, false);
    SXcbWindowTestAccess::delayed(test, view, true);
    SXcbWindowTestAccess::lost(test, view);
    xcb_disconnect(connection);
}

}   //  namespace device_tests

#endif
