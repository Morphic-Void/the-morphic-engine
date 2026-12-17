
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    x11_probe.hpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    17 Dec 26
//
//  Independent client of the loaded Platform's borrowed X11 descriptor.

#pragma once

#include "framework/platform/window.hpp"
#include "debug/macros.hpp"
#include <cstdlib>
#include <xcb/xcb.h>

namespace pump_tests
{

class CX11Probe
{
public:
    enum class EStep { initial, focus, resize, maximise, restore, minimise, show, close, loss, verification, complete };

    const char* scenario{};
    EStep step{};
    bool replacement{};
    bool is(const char* const name) const noexcept { return scenario && !std::strcmp(scenario, name); }
    bool full() const noexcept
    {
        return !replacement && (is("x11-full") || is("x11-desktop-full") || is("x11-decline") || is("x11-fallback"));
    }
    bool loss() const noexcept { return is("x11-loss") || is("x11-destroy"); }
    services::EServiceStatus expected() const noexcept
    {
        using services::EServiceStatus;
        if (is("x11-headless"))
        {
            return EServiceStatus::unavailable;
        }
        if (is("x11-timeout"))
        {
            return EServiceStatus::timed_out;
        }
        if (is("x11-preloss") || is("x11-preclose") || is("x11-badid"))
        {
            return EServiceStatus::native_failure;
        }
        return EServiceStatus::success;
    }

    bool open(const platform::windows::SWindowViewV1& view) noexcept
    {
        using namespace platform::windows;
        const SX11Window& x = view.x11;
        const bool requested = view.creation.requested == EWindowMode::fullscreen_windowed;
        if ((view.kind != ENativeWindow::x11) || (requested != full()) ||
            (is("x11-full") && requested && view.creation.fallback) ||
            ((is("x11-decline") || is("x11-fallback")) && requested && !view.creation.fallback) ||
            (replacement && ((m_token == view.window.value) || !std::memcmp(m_old, x.identity, sizeof(m_old)))))
        {
            return false;
        }
        if (setenv("DISPLAY", "invalid-display", 1))
        {
            return false;
        }
        int screen{};
        m_connection = xcb_connect(x.display, &screen);
        if (setenv("DISPLAY", x.display, 1) || !m_connection || xcb_connection_has_error(m_connection) ||
            (static_cast<unsigned>(screen) != x.screen))
        {
            return false;
        }
        xcb_screen_iterator_t it = xcb_setup_roots_iterator(xcb_get_setup(m_connection));
        for (int i = 0; (i < screen) && it.rem; ++i) xcb_screen_next(&it);
        if (!it.rem || (it.data->root != x.root))
        {
            return false;
        }
        m_root = x.root;
        m_client = x.client;
        m_token = view.window.value;
        m_property = atom("_MORPHIC_WINDOW_ID");
        const auto geometry = xcb_get_geometry(m_connection, x.client);
        const auto attributes = xcb_get_window_attributes(m_connection, x.client);
        auto* const g = xcb_get_geometry_reply(m_connection, geometry, nullptr);
        auto* const a = xcb_get_window_attributes_reply(m_connection, attributes, nullptr);
        const bool valid = g && a && (g->root == x.root) && (a->visual == x.visual);
        std::free(g);
        std::free(a);
        auto* const property = xcb_get_property_reply(m_connection, query(), nullptr);
        bool verified = matches(property, x.identity) && !matches(property, m_old);
        if (verified)
        {
            const xcb_get_property_reply_t original = *property;
            property->type = XCB_ATOM_STRING;
            verified &= !matches(property, x.identity);
            *property = original;
            property->format = 8u;
            verified &= !matches(property, x.identity);
            *property = original;
            property->value_len = 3u;
            verified &= !matches(property, x.identity);
            *property = original;
            property->bytes_after = 4u;
            verified &= !matches(property, x.identity);
        }
        std::free(property);
        if (!valid || !verified) return false;
        std::memcpy(m_old, x.identity, sizeof(m_old));
        MV_LOG(info, "X11 verified independent identity and negatives token {} client {} mode {} fallback {}",
            m_token, m_client, static_cast<unsigned>(view.creation.established), view.creation.fallback);
        return true;
    }

    bool advance(const platform::windows::SWindowSnapshot& value) noexcept
    {
        using namespace platform::windows;
        if ((step == EStep::initial) && is("x11-early") && !replacement)
        {
            if ((value.phase != EWindowPhase::close_pending) || (value.close_request != 1u))
            {
                return false;
            }
            step = EStep::close;
        }
        if ((step == EStep::initial) && (value.phase != EWindowPhase::open))
        {
            return false;
        }
        if (value.revision != m_revision)
        {
            m_revision = value.revision;
            MV_LOG(info, "X11 revision {} presentation {} origin {} {} extent {} {}",
                value.revision, value.presentation_revision, value.origin_x, value.origin_y, value.pixel_width, value.pixel_height);
            MV_LOG(info, "X11 visible {} focus {} axes {} {} mode {}",
                static_cast<unsigned>(value.visibility), static_cast<unsigned>(value.focus),
                static_cast<unsigned>(value.maximised_x), static_cast<unsigned>(value.maximised_y),
                static_cast<unsigned>(value.mode));
        }
        if (!value.extent_valid || (value.dpi != 96u) || (value.dpi_source != EDpiSource::default_scale) ||
            (value.logical_width != value.pixel_width) || (value.logical_height != value.pixel_height))
        {
            return false;
        }
        switch (step)
        {
            case EStep::initial:
            {
                if (is("x11-iconic") && !replacement)
                {
                    if (value.visibility != EVisibility::minimised)
                    {
                        return false;
                    }
                    xcb_map_window(m_connection, m_client);
                    step = EStep::show;
                    break;
                }
                if (!value.drawable() || !value.origin_valid)
                {
                    return true;
                }
                if (replacement || is("x11-shutdown"))
                {
                    m_pending = query();
                    step = EStep::verification;
                }
                else if (loss())
                {
                    if (is("x11-destroy")) xcb_destroy_window(m_connection, m_client);
                    else message("_MORPHIC_TEST_DISCONNECT", 0u);
                    step = EStep::loss;
                }
                else if (is("x11-buffered"))
                {
                    //  A single flush produces more events than the dispatch
                    //  limit. Only the last event carries a valid close.
                    xcb_client_message_event_t invalid{};
                    invalid.response_type = XCB_CLIENT_MESSAGE;
                    invalid.window = m_client;
                    invalid.format = 8u;
                    invalid.type = atom("WM_PROTOCOLS");
                    invalid.data.data32[0] = atom("WM_DELETE_WINDOW");
                    for (unsigned i = 0u; i < 192u; ++i)
                    {
                        xcb_send_event(m_connection, false, m_client, 0u, reinterpret_cast<const char*>(&invalid));
                    }
                    invalid.format = 32u;
                    xcb_send_event(m_connection, false, m_client, 0u, reinterpret_cast<const char*>(&invalid));
                    step = EStep::close;
                }
                else if (full() || is("x11-slow") || is("x11-suspend") || is("x11-flood"))
                {
                    close_request();
                }
                else
                {
                    m_x = value.origin_x;
                    m_y = value.origin_y;
                    m_width = value.pixel_width;
                    if (is("x11-desktop")) message("_NET_ACTIVE_WINDOW", 2u);
                    else xcb_set_input_focus(m_connection, XCB_INPUT_FOCUS_PARENT, m_client, XCB_CURRENT_TIME);
                    step = EStep::focus;
                }
                break;
            }
            case EStep::focus:
            {
                if (value.focus != EObservation::yes)
                {
                    return true;
                }
                const std::uint32_t geometry[]{ 47u, 59u, ((m_width == 512u) ? 480u : 512u), 320u };
                xcb_configure_window(m_connection, m_client, (XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y |
                    XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT), geometry);
                step = EStep::resize;
                break;
            }
            case EStep::resize:
            {
                if ((value.pixel_width == m_width) || !value.origin_valid ||
                    ((value.origin_x == m_x) && (value.origin_y == m_y)))
                {
                    return true;
                }
                maximise(true);
                step = EStep::maximise;
                break;
            }
            case EStep::maximise:
            {
                if ((value.maximised_x != EObservation::yes) || (value.maximised_y != EObservation::yes))
                {
                    return true;
                }
                maximise(false);
                step = EStep::restore;
                break;
            }
            case EStep::restore:
            {
                if ((value.maximised_x != EObservation::no) || (value.maximised_y != EObservation::no))
                {
                    return true;
                }
                if (is("x11-desktop")) message("WM_CHANGE_STATE", 3u);
                else
                {
                    const std::uint32_t iconic[]{ 3u, 0u };
                    const xcb_atom_t wm = atom("WM_STATE");
                    xcb_change_property(m_connection, XCB_PROP_MODE_REPLACE, m_client, wm, wm, 32u, 2u, iconic);
                    xcb_unmap_window(m_connection, m_client);
                }
                step = EStep::minimise;
                break;
            }
            case EStep::minimise:
            {
                if (value.visibility != EVisibility::minimised)
                {
                    return true;
                }
                if (value.drawable() || !value.pixel_width || !value.pixel_height)
                {
                    return false;
                }
                m_minimised = value.presentation_revision;
                if (!is("x11-desktop")) xcb_delete_property(m_connection, m_client, atom("WM_STATE"));
                xcb_map_window(m_connection, m_client);
                if (is("x11-desktop")) message("_NET_ACTIVE_WINDOW", 2u);
                step = EStep::show;
                break;
            }
            case EStep::show:
            {
                if (!value.drawable()) return true;
                if (value.presentation_revision <= m_minimised)
                {
                    return false;
                }
                MV_LOG(info, "X11 restored drawable client");
                close_request();
                break;
            }
            case EStep::close:
            {
                if ((value.phase == EWindowPhase::close_pending) && value.close_request)
                {
                    MV_LOG(info, "X11 close intent {}", value.close_request);
                    step = EStep::complete;
                }
                break;
            }
            case EStep::loss:
            case EStep::verification:
            case EStep::complete:
            {
                return true;
            }
        }
        return xcb_flush(m_connection) > 0;
    }

    bool finish() noexcept
    {
        if (!m_connection) return true;
        bool success = true;
        if (step == EStep::verification)
        {
            auto* const property = xcb_get_property_reply(m_connection, m_pending, nullptr);
            success = matches(property, m_old);
            std::free(property);
            if (success) MV_LOG(info, "X11 verification settled during shutdown before quiescence");
        }
        xcb_disconnect(m_connection);
        m_connection = nullptr;
        return success;
    }

private:
    xcb_connection_t* m_connection{};
    xcb_atom_t m_property{};
    xcb_window_t m_root{}, m_client{};
    xcb_get_property_cookie_t m_pending{};
    std::uint32_t m_old[4]{}, m_width{};
    std::int32_t m_x{}, m_y{};
    std::uint64_t m_token{}, m_revision{}, m_minimised{};

    xcb_atom_t atom(const char* const name) const noexcept
    {
        auto* const reply = xcb_intern_atom_reply(m_connection, xcb_intern_atom(m_connection, false,
            static_cast<std::uint16_t>(std::strlen(name)), name), nullptr);
        const xcb_atom_t result = reply ? reply->atom : 0u;
        std::free(reply);
        return result;
    }
    xcb_get_property_cookie_t query() const noexcept
    {
        return xcb_get_property(m_connection, false, m_client, m_property, XCB_GET_PROPERTY_TYPE_ANY, 0u, 4u);
    }
    static bool matches(const xcb_get_property_reply_t* const property, const std::uint32_t* const expected) noexcept
    {
        return property && (property->type == XCB_ATOM_CARDINAL) && (property->format == 32u) &&
            (property->value_len == 4u) && !property->bytes_after &&
            !std::memcmp(xcb_get_property_value(property), expected, 16u);
    }
    void message(const char* const name, const unsigned first, const unsigned second = 0u,
        const unsigned third = 0u, const bool direct = false) const noexcept
    {
        xcb_client_message_event_t event{};
        event.response_type = XCB_CLIENT_MESSAGE;
        event.window = m_client;
        event.type = atom(name);
        event.format = 32u;
        event.data.data32[0] = first;
        event.data.data32[1] = second;
        event.data.data32[2] = third;
        event.data.data32[3] = 1u;
        xcb_send_event(m_connection, false, (direct ? m_client : m_root),
            (direct ? 0u : (XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT | XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY)),
            reinterpret_cast<const char*>(&event));
    }
    void maximise(const bool enabled) const noexcept
    {
        const xcb_atom_t axes[]{ atom("_NET_WM_STATE_MAXIMIZED_HORZ"), atom("_NET_WM_STATE_MAXIMIZED_VERT") };
        if (is("x11-desktop")) message("_NET_WM_STATE", enabled, axes[0], axes[1]);
        else xcb_change_property(m_connection, XCB_PROP_MODE_REPLACE, m_client, atom("_NET_WM_STATE"),
            XCB_ATOM_ATOM, 32u, (enabled ? 2u : 0u), axes);
    }
    void close_request() noexcept
    {
        message("WM_PROTOCOLS", atom("WM_DELETE_WINDOW"), 0u, 0u, true);
        step = EStep::close;
    }
};

}   // namespace pump_tests
