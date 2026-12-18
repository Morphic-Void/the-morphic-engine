
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_window_xcb.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    18 Dec 26
//
//  Worker-owned XCB connection and nonblocking verification of Platform's client.

#include "runtime/vulkan/device/vulkan_window.hpp"

#if MV_PLATFORM_LINUX
#include "platform/threading/awake_clock.hpp"
#include <cstdlib>
#include <poll.h>
#include <xcb/xcb.h>
#include <xcb/xcbext.h>

namespace rendering::vulkan
{

bool CWindowSession::fail_client(const char* const operation, const unsigned protocol) noexcept
{
    const int connection = m_xcb.connection ? xcb_connection_has_error(m_xcb.connection) : 0;
    MV_LOG_RICH(info, "Vulkan XCB verification failed at %s connection %d protocol %u client %u",
        operation, connection, protocol, m_xcb.client);
    m_operation = operation;
    fail(EDeviceOutcome::query_failed);
    return false;
}

bool CWindowSession::connected() noexcept
{
    if (!m_xcb.connection) return false;
    // A peer hangup may precede XCB's next read. Leave WSI events untouched.
    pollfd descriptor{ xcb_get_file_descriptor(m_xcb.connection), 0, 0 };
    if (xcb_connection_has_error(m_xcb.connection) || (descriptor.fd < 0) ||
        ((poll(&descriptor, 1u, 0) > 0) && descriptor.revents))
    {
        return fail_client("XCB connection");
    }
    return true;
}

bool CWindowSession::connect_client() noexcept
{
    const platform::windows::SX11Window& x = m_view->x11;
    m_xcb.client = x.client;
    m_xcb.screen = x.screen;
    m_xcb.root = x.root;
    m_xcb.visual = x.visual;
    std::memcpy(m_xcb.identity, x.identity, sizeof(x.identity));
    int screen{};
    // Even an errored connection must be retired by the owner.
    m_xcb.connection = xcb_connect(x.display, &screen);
    xcb_connection_t* const connection = m_xcb.connection;
    if (!connection || xcb_connection_has_error(connection))
    {
        return fail_client("xcb_connect");
    }
    const xcb_setup_t* const setup = xcb_get_setup(connection);
    if (!setup || (screen < 0) || (static_cast<unsigned>(screen) != x.screen))
    {
        return fail_client("screen");
    }
    xcb_screen_iterator_t it = xcb_setup_roots_iterator(setup);
    for (int i = 0; (i < screen) && it.rem; ++i) xcb_screen_next(&it);
    if (!it.rem || (it.data->root != x.root))
    {
        return fail_client("screen root");
    }

    constexpr char atom[] = "_MORPHIC_WINDOW_ID";
    m_xcb.sequences[0] = xcb_get_geometry(connection, x.client).sequence;
    m_xcb.sequences[1] = xcb_get_window_attributes(connection, x.client).sequence;
    m_xcb.sequences[2] = xcb_intern_atom(connection, 1u, (sizeof(atom) - 1u), atom).sequence;
    if (!m_xcb.sequences[0] || !m_xcb.sequences[1] || !m_xcb.sequences[2] || (xcb_flush(connection) <= 0))
    {
        return fail_client("client requests");
    }
    return true;
}

bool CWindowSession::accept_reply(const void* const reply) noexcept
{
    switch (m_xcb.step)
    {
        case EXcbStep::geometry:
        {
            const auto* const geometry = static_cast<const xcb_get_geometry_reply_t*>(reply);
            if (geometry->length || (geometry->root != m_xcb.root))
            {
                return false;
            }
            m_xcb.step = EXcbStep::attributes;
            return true;
        }
        case EXcbStep::attributes:
        {
            const auto* const attributes = static_cast<const xcb_get_window_attributes_reply_t*>(reply);
            constexpr std::uint32_t extra_words = (sizeof(xcb_get_window_attributes_reply_t) - 32u) >> 2u;
            if ((attributes->length != extra_words) || (attributes->visual != m_xcb.visual) ||
                (attributes->_class != XCB_WINDOW_CLASS_INPUT_OUTPUT))
            {
                return false;
            }
            m_xcb.step = EXcbStep::atom;
            return true;
        }
        case EXcbStep::atom:
        {
            const auto* const atom = static_cast<const xcb_intern_atom_reply_t*>(reply);
            if (atom->length || !atom->atom)
            {
                return false;
            }
            m_xcb.sequences[3] = xcb_get_property(m_xcb.connection, 0u, m_xcb.client,
                atom->atom, XCB_ATOM_CARDINAL, 0u, 4u).sequence;
            if (!m_xcb.sequences[3] || (xcb_flush(m_xcb.connection) <= 0))
            {
                return false;
            }
            m_xcb.step = EXcbStep::property;
            return true;
        }
        case EXcbStep::property:
        {
            const auto* const property = static_cast<const xcb_get_property_reply_t*>(reply);
            if ((property->type != XCB_ATOM_CARDINAL) || (property->format != 32u) || (property->length != 4u) ||
                (property->value_len != 4u) || property->bytes_after ||
                std::memcmp(xcb_get_property_value(property), m_xcb.identity, sizeof(m_xcb.identity)))
            {
                return false;
            }
            m_xcb.step = EXcbStep::verified;
            return true;
        }
        case EXcbStep::verified:
        {
            return false;
        }
    }
    return false;
}

bool CWindowSession::verify_client(bool& continuation) noexcept
{
    if (!ready()) return false;
    if ((m_view->kind != platform::windows::ENativeWindow::x11) || !m_view->is_valid() ||
        (m_view->provider.value != m_provider.value) || (m_view->window.value != m_window.value) ||
        !m_view->controller || (m_view->creation.requested != platform::windows::EWindowMode::windowed))
    {
        fail(EDeviceOutcome::invalid_request);
        return false;
    }
    if (!m_xcb.connection)
    {
        if (connect_client()) continuation = true;
        return false;
    }
    const platform::windows::SX11Window& x = m_view->x11;
    if ((m_xcb.client != x.client) || (m_xcb.screen != x.screen) || (m_xcb.root != x.root) ||
        (m_xcb.visual != x.visual) || std::memcmp(m_xcb.identity, x.identity, sizeof(x.identity)))
    {
        return fail_client("descriptor changed");
    }
    if (!connected()) return false;
    std::uint64_t now{};
    if (m_xcb.deadline != UINT64_MAX)
    {
        if (platform::threading::query_awake_nanoseconds(now).code != platform::threading::EWaitError::none)
        {
            return fail_client("reply clock");
        }
        if (now < m_xcb.deadline) return false;
        m_xcb.deadline = UINT64_MAX;
    }

    // At most four replies. XCB may already have buffered the next reply
    // without leaving the connection's file descriptor readable.
    while (m_xcb.step != EXcbStep::verified)
    {
        static constexpr const char* operations[]{ "geometry", "attributes", "identity atom", "identity property" };
        const unsigned index = static_cast<unsigned>(m_xcb.step);
        xcb_generic_error_t* error{};
        void* reply{};
        const bool received = xcb_poll_for_reply(m_xcb.connection, m_xcb.sequences[index], &reply, &error);
        const unsigned protocol = error ? error->error_code : 0u;
        const bool broken = error || xcb_connection_has_error(m_xcb.connection);
        const bool accepted = received && !broken && reply && accept_reply(reply);
        std::free(reply);
        std::free(error);
        if (broken || (received && !accepted))
        {
            return fail_client(operations[index], protocol);
        }
        if (!received)
        {
            constexpr std::uint64_t interval = 1000000u;
            if ((platform::threading::query_awake_nanoseconds(now).code != platform::threading::EWaitError::none) ||
                (now >= (UINT64_MAX - interval)))
            {
                return fail_client("reply clock");
            }
            m_xcb.deadline = now + interval;
            return false;
        }
    }
    return true;
}

void CWindowSession::disconnect_client() noexcept
{
    if (!m_xcb.connection) return;
    xcb_disconnect(m_xcb.connection);
    MV_LOG(info, "Vulkan disconnected XCB client {}", m_xcb.client);
    m_xcb = {};
}

}   //  namespace rendering::vulkan

#endif
