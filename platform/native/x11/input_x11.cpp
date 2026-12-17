
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    input_x11.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    17 Dec 26
//
//  Negotiate and select one client master pair without consuming window events.

#include "platform/platform_defines.hpp"
#if MV_PLATFORM_LINUX
#include "native/x11/input_x11.hpp"
#include <cstdlib>
#include <xcb/xcb.h>
#include <xcb/xcbext.h>
#include <xcb/xinput.h>
//  The generated C header uses a C++ keyword as a field name.
#define explicit explicit_field
#include <xcb/xkb.h>
#undef explicit
#include <xkbcommon/xkbcommon-x11.h>

namespace platform::native
{

using services::EServiceStatus;

struct SMask
{
    xcb_input_event_mask_t header;
    std::uint32_t bits;
};
static_assert(sizeof(SMask) == 8u);

static void select_pair(SX11Input& input, xcb_connection_t* const connection,
    const xcb_window_t client, const bool enable) noexcept
{
    constexpr unsigned keys = XCB_INPUT_XI_EVENT_MASK_KEY_PRESS | XCB_INPUT_XI_EVENT_MASK_KEY_RELEASE;
    constexpr unsigned pointer = XCB_INPUT_XI_EVENT_MASK_BUTTON_PRESS | XCB_INPUT_XI_EVENT_MASK_BUTTON_RELEASE |
        XCB_INPUT_XI_EVENT_MASK_MOTION;
    constexpr unsigned changes = XCB_INPUT_XI_EVENT_MASK_HIERARCHY | XCB_INPUT_XI_EVENT_MASK_DEVICE_CHANGED;
    const SMask masks[]{
        { { XCB_INPUT_DEVICE_ALL, 1u }, (enable ? changes : 0u) },
        { { input.pointer, 1u }, (enable ? pointer : 0u) },
        { { input.keyboard, 1u }, (enable ? keys : 0u) }
    };
    input.xi_selection = xcb_input_xi_select_events_checked(connection, client, 3u, &masks[0].header).sequence;
    constexpr unsigned events = XCB_XKB_EVENT_TYPE_NEW_KEYBOARD_NOTIFY | XCB_XKB_EVENT_TYPE_MAP_NOTIFY |
        XCB_XKB_EVENT_TYPE_NAMES_NOTIFY | XCB_XKB_EVENT_TYPE_STATE_NOTIFY;
    constexpr unsigned map_parts = 0xffu;
    input.xkb_selection = xcb_xkb_select_events_checked(connection, input.keyboard, events,
        (enable ? 0u : events), (enable ? events : 0u), map_parts, (enable ? map_parts : 0u), nullptr).sequence;
    input.selected = enable;
}

static bool master(const void* const data, const std::uint16_t id, const std::uint16_t type,
    const std::uint16_t partner) noexcept
{
    const auto& reply = *static_cast<const xcb_input_xi_query_device_reply_t*>(data);
    if ((reply.num_infos != 1u) || (reply.length < (sizeof(xcb_input_xi_device_info_t) >> 2u)))
    {
        return false;
    }
    const auto& info = *xcb_input_xi_query_device_infos_iterator(&reply).data;
    return info.enabled && (info.deviceid == id) && (info.type == type) && (info.attachment == partner);
}

//  XI1-only servers can advertise XInput but reject XIQueryVersion.
static constexpr EServiceStatus reply_failure(const SX11Input::EStep step, const unsigned error) noexcept
{
    if ((step == SX11Input::EStep::version) && (error == XCB_REQUEST))
    {
        return EServiceStatus::unsupported;
    }
    return EServiceStatus::native_failure;
}
static_assert(reply_failure(SX11Input::EStep::version, XCB_REQUEST) == EServiceStatus::unsupported);
static_assert(reply_failure(SX11Input::EStep::version, XCB_VALUE) == EServiceStatus::native_failure);
static_assert(reply_failure(SX11Input::EStep::pointer, XCB_REQUEST) == EServiceStatus::native_failure);

void SX11Input::release() noexcept
{
    xkb_state_unref(state);
    xkb_keymap_unref(keymap);
    xkb_context_unref(context);
    *this = {};
}

bool SX11Input::advance(SWindow& window, xcb_connection_t* const connection) noexcept
{
    const xcb_window_t client = window.x11.client;
    if (window.attachment == EDesktopAttachment::retiring)
    {
        if (pending) xcb_discard_reply(connection, sequence);
        if (selected)
        {
            if (step == EStep::selection)
            {
                xcb_discard_reply(connection, xi_selection);
                xcb_discard_reply(connection, xkb_selection);
            }
            select_pair(*this, connection, client, false);
            //  Device removal can invalidate the old IDs. No reply can
            //  restore authority, and later requests follow these clears.
            xcb_discard_reply(connection, xi_selection);
            xcb_discard_reply(connection, xkb_selection);
        }
        release();
        window.attachment = EDesktopAttachment::idle;
        return true;
    }

    const auto finish = [&](const EServiceStatus result)
    {
        window.desktop_status = result;
        window.attachment = EDesktopAttachment::complete;
    };
    void* data{};
    if (pending)
    {
        xcb_generic_error_t* error{};
        if (!xcb_poll_for_reply(connection, sequence, &data, &error))
        {
            return false;
        }
        pending = false;
        if (error || !data)
        {
            finish(reply_failure(step, (error ? error->error_code : 0u)));
            std::free(error);
            std::free(data);
            return true;
        }
    }

    switch (step)
    {
        case EStep::extensions:
        {
            const auto* const xi = xcb_get_extension_data(connection, &xcb_input_id);
            if (!xi || !xi->present || !xkb_x11_setup_xkb_extension(connection, XKB_X11_MIN_MAJOR_XKB_VERSION,
                XKB_X11_MIN_MINOR_XKB_VERSION, XKB_X11_SETUP_XKB_EXTENSION_NO_FLAGS, nullptr, nullptr, &xkb_event, nullptr))
            {
                finish(EServiceStatus::unsupported);
                break;
            }
            opcode = xi->major_opcode;
            sequence = xcb_input_xi_query_version(connection, 2u, 1u).sequence;
            pending = true;
            step = EStep::version;
            break;
        }
        case EStep::version:
        {
            const auto& version = *static_cast<const xcb_input_xi_query_version_reply_t*>(data);
            if ((version.major_version != 2u) || (version.minor_version < 1u))
            {
                finish(EServiceStatus::unsupported);
                break;
            }
            step = EStep::keyboard;
            break;
        }
        case EStep::keyboard:
        {
            const std::int32_t id = xkb_x11_get_core_keyboard_device_id(connection);
            if ((id <= 1) || (id > 255))
            {
                finish(EServiceStatus::native_failure);
                break;
            }
            keyboard = static_cast<std::uint16_t>(id);
            sequence = xcb_input_xi_get_client_pointer(connection, client).sequence;
            pending = true;
            step = EStep::pointer;
            break;
        }
        case EStep::pointer:
        {
            const auto& reply = *static_cast<const xcb_input_xi_get_client_pointer_reply_t*>(data);
            pointer = reply.deviceid;
            if (!reply.set || (pointer <= 1u) || (pointer == keyboard))
            {
                finish(EServiceStatus::native_failure);
                break;
            }
            sequence = xcb_input_xi_query_device(connection, pointer).sequence;
            pending = true;
            step = EStep::pointer_info;
            break;
        }
        case EStep::pointer_info:
        {
            if (!master(data, pointer, XCB_INPUT_DEVICE_TYPE_MASTER_POINTER, keyboard))
            {
                finish(EServiceStatus::native_failure);
                break;
            }
            sequence = xcb_input_xi_query_device(connection, keyboard).sequence;
            pending = true;
            step = EStep::keyboard_info;
            break;
        }
        case EStep::keyboard_info:
        {
            if (!master(data, keyboard, XCB_INPUT_DEVICE_TYPE_MASTER_KEYBOARD, pointer))
            {
                finish(EServiceStatus::native_failure);
                break;
            }
            select_pair(*this, connection, client, true);
            //  Fence both checked void requests before inspecting their errors.
            sequence = xcb_get_input_focus(connection).sequence;
            pending = true;
            step = EStep::selection;
            break;
        }
        case EStep::selection:
        {
            xcb_generic_error_t* const xi_error = xcb_request_check(connection, { xi_selection });
            xcb_generic_error_t* const xkb_error = xcb_request_check(connection, { xkb_selection });
            step = EStep::map;
            if (xi_error || xkb_error) finish(EServiceStatus::native_failure);
            std::free(xi_error);
            std::free(xkb_error);
            break;
        }
        case EStep::map:
        {
            context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
            if (!context)
            {
                finish(EServiceStatus::allocation_failed);
                break;
            }
            keymap = xkb_x11_keymap_new_from_device(context, connection, keyboard, XKB_KEYMAP_COMPILE_NO_FLAGS);
            if (!keymap) finish(EServiceStatus::native_failure);
            else step = EStep::state;
            break;
        }
        case EStep::state:
        {
            state = xkb_x11_state_new_from_device(keymap, connection, keyboard);
            //  Keep acquisition unavailable until dispatch and cutover exist.
            finish((state ? EServiceStatus::unsupported : EServiceStatus::native_failure));
            break;
        }
    }
    std::free(data);
    return true;
}

}   //  namespace platform::native
#endif
