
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
#include <cstring>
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

bool SX11Focus::interrupt(const bool entering, const unsigned mode, const unsigned detail) noexcept
{
    //  Pointer traversal alone does not transfer keyboard ownership.
    if (detail == XCB_NOTIFY_DETAIL_POINTER) return false;
    stale = true;
    grabbed = (mode == XCB_NOTIFY_MODE_GRAB) || (mode == XCB_NOTIFY_MODE_WHILE_GRABBED);
    return !entering || grabbed;
}

unsigned SX11Input::begin_sample(xcb_connection_t* const connection, const std::uint32_t client,
    const std::uint64_t epoch, const bool actions, unsigned* const sequences) noexcept
{
    sample = {};
    sample.epoch = epoch;
    sample.actions = actions;
    if (!actions)
    {
        sample.point = xcb_get_input_focus(connection).sequence;
        sequences[0] = sample.point;
        return 1u;
    }
    sample.keys = xcb_query_keymap(connection).sequence;
    sample.point = xcb_input_xi_query_pointer(connection, client, pointer).sequence;
    sequences[0] = sample.keys;
    sequences[1] = sample.point;
    return 2u;
}

static constexpr unsigned k_buttons[]{ 1u, 3u, 2u, 8u, 9u };

bool SX11Input::baseline(SWindow& window, const void* const keys, const void* const position,
    runtime::SInputObservation& observation) noexcept
{
    using namespace runtime::input_control;
    const auto& bitmap = *static_cast<const xcb_query_keymap_reply_t*>(keys);
    const auto& reply = *static_cast<const xcb_input_xi_query_pointer_reply_t*>(position);
    constexpr unsigned fixed = (sizeof(reply) - 32u) >> 2u;
    if ((bitmap.length != 2u) || (reply.length != (fixed + reply.buttons_len)) ||
        (reply.root != window.x11.root) || !reply.same_screen)
    {
        return false;
    }
    std::memcpy(held, bitmap.keys, sizeof(held));
    xkb_state_update_mask(state, reply.mods.base, reply.mods.latched, reply.mods.locked,
        reply.group.base, reply.group.latched, reply.group.locked);
    SDesktop& desktop = window.desktop;
    const std::uint32_t* const mask = xcb_input_xi_query_pointer_buttons(&reply);
    for (unsigned i = 0u; i < SDesktop::k_button_slots; ++i)
    {
        desktop.buttons_known[i] = reply.buttons_len != 0u;
        desktop.buttons[i] = desktop.buttons_known[i] && (mask[0] & (1u << k_buttons[i]));
        if (desktop.buttons_known[i])
        {
            observation.controls[observation.count++] = { (k_first_mouse_button + i), (desktop.buttons[i] ? 1.0f : 0.0f) };
        }
    }
    desktop.position_known = true;
    desktop.x = static_cast<float>(reply.win_x) / 65536.0f;
    desktop.y = static_cast<float>(reply.win_y) / 65536.0f;
    observation.controls[observation.count++] = { k_mouse_position, desktop.x, desktop.y };
    observation.controls[observation.count++] = { k_mouse_wheel };
    return true;
}

//  XI2 device events have two variable masks, then one FP3232 value per
//  asserted valuator. Bound the scan before touching any variable data.
static bool device_length(const xcb_input_key_press_event_t& event) noexcept
{
    constexpr unsigned fixed = (sizeof(event) - sizeof(xcb_ge_generic_event_t)) >> 2u;
    const unsigned words = fixed + event.buttons_len + event.valuators_len;
    if ((event.length < words) || (event.valuators_len > 8u))
    {
        return false;
    }
    const std::uint32_t* const axes = xcb_input_key_press_valuator_mask(&event);
    unsigned values{};
    for (unsigned i = 0u; i < event.valuators_len; ++i)
    {
        for (std::uint32_t bits = axes[i]; bits; bits &= (bits - 1u)) ++values;
    }
    return event.length == (words + (values << 1u));
}

bool SX11Input::event(SWindow& window, const void* const data) noexcept
{
    const auto& incoming = *static_cast<const xcb_generic_event_t*>(data);
    if (incoming.response_type == xkb_event)
    {
        const auto& notify = *static_cast<const xcb_xkb_state_notify_event_t*>(data);
        if (notify.deviceID != keyboard) return true;
        if ((notify.xkbType == XCB_XKB_MAP_NOTIFY) || (notify.xkbType == XCB_XKB_NAMES_NOTIFY) ||
            (notify.xkbType == XCB_XKB_NEW_KEYBOARD_NOTIFY))
        {
            sample.change(incoming.full_sequence);
        }
        return true;
    }
    if (incoming.response_type != XCB_GE_GENERIC)
    {
        return true;
    }
    const auto& ge = *static_cast<const xcb_ge_generic_event_t*>(data);
    if (ge.extension != opcode) return true;
    if (ge.event_type == XCB_INPUT_HIERARCHY)
    {
        sample.change(ge.full_sequence);
        return true;
    }
    if ((ge.event_type < XCB_INPUT_KEY_PRESS) || (ge.event_type > XCB_INPUT_MOTION))
    {
        return true;
    }
    const bool key = ge.event_type <= XCB_INPUT_KEY_RELEASE;
    if (ge.length < ((sizeof(xcb_input_key_press_event_t) - sizeof(ge)) >> 2u))
    {
        return false;
    }
    const auto& device = *static_cast<const xcb_input_key_press_event_t*>(data);
    if ((device.deviceid != (key ? keyboard : pointer)) || (device.event != window.x11.client))
    {
        return true;
    }
    if ((device.root != window.x11.root) || !device_length(device))
    {
        return false;
    }
    if (key && !(device.flags & XCB_INPUT_KEY_EVENT_FLAGS_KEY_REPEAT)) sample.change(ge.full_sequence);
    return true;
}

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
