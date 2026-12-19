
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
#include "runtime/platform_runtime.hpp"
#include "debug/macros.hpp"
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

static constexpr std::uint32_t k_pointer_mask = XCB_INPUT_XI_EVENT_MASK_BUTTON_PRESS | XCB_INPUT_XI_EVENT_MASK_BUTTON_RELEASE |
    XCB_INPUT_XI_EVENT_MASK_MOTION | XCB_INPUT_XI_EVENT_MASK_ENTER | XCB_INPUT_XI_EVENT_MASK_LEAVE;

unsigned SX11Capture::begin(SWindow& window, xcb_connection_t* const connection, const std::uint16_t pointer) noexcept
{
    if (window.capture == ECaptureOperation::acquiring)
    {
        //  Retain the requested device even if the active pair changes
        //  before the server reports whether it granted ownership.
        device = pointer;
        return xcb_input_xi_grab_device(connection, window.x11.client, XCB_CURRENT_TIME, XCB_NONE, device,
            XCB_GRAB_MODE_ASYNC, XCB_GRAB_MODE_ASYNC, false, 1u, &k_pointer_mask).sequence;
    }
    ungrab = xcb_input_xi_ungrab_device_checked(connection, XCB_CURRENT_TIME, device).sequence;
    return xcb_get_input_focus(connection).sequence;
}

unsigned SX11Capture::settle(SWindow& window, xcb_connection_t* const connection, const void* const reply) noexcept
{
    if (window.capture == ECaptureOperation::acquiring)
    {
        const auto* const result = static_cast<const xcb_input_xi_grab_device_reply_t*>(reply);
        const bool granted = result && (result->status == XCB_GRAB_STATUS_SUCCESS);
        if (!granted) device = 0u;
        window.runtime->capture_reply(granted);
        return 0u;
    }
    xcb_generic_error_t* const error = xcb_request_check(connection, { ungrab });
    unsigned failure{};
    if (error)
    {
        const auto* const xi = xcb_get_extension_data(connection, &xcb_input_id);
        //  A removed master can no longer carry a grab. Other errors
        //  leave cleanup unresolved until the dedicated stream disconnects.
        if (!xi || !xi->present || (error->error_code != (xi->first_error + XCB_INPUT_DEVICE)))
        {
            failure = error->error_code;
        }
        std::free(error);
    }
    if (!failure) device = 0u;
    window.runtime->capture_reply(!failure);
    return failure;
}

static void select_pair(SX11Input& input, xcb_connection_t* const connection,
    const xcb_window_t client, const bool enable) noexcept
{
    constexpr unsigned keys = XCB_INPUT_XI_EVENT_MASK_KEY_PRESS | XCB_INPUT_XI_EVENT_MASK_KEY_RELEASE;
    constexpr unsigned changes = XCB_INPUT_XI_EVENT_MASK_HIERARCHY | XCB_INPUT_XI_EVENT_MASK_DEVICE_CHANGED;
    const SMask masks[]{
        { { XCB_INPUT_DEVICE_ALL, 1u }, (enable ? changes : 0u) },
        { { input.pointer, 1u }, (enable ? k_pointer_mask : 0u) },
        { { input.keyboard, 1u }, (enable ? keys : 0u) }
    };
    if (enable)
    {
        input.xi_selection = xcb_input_xi_select_events_checked(connection, client, 3u, &masks[0].header).sequence;
        input.selection_fence = true;
    }
    else
    {
        //  A vanished device can invalidate a whole mask list. Clear each
        //  selection independently, in order before any replacement selects.
        for (const SMask& mask : masks)
        {
            const unsigned clear = xcb_input_xi_select_events_checked(connection, client, 1u, &mask.header).sequence;
            xcb_discard_reply(connection, clear);
        }
    }
    constexpr unsigned events = XCB_XKB_EVENT_TYPE_NEW_KEYBOARD_NOTIFY | XCB_XKB_EVENT_TYPE_MAP_NOTIFY |
        XCB_XKB_EVENT_TYPE_NAMES_NOTIFY | XCB_XKB_EVENT_TYPE_STATE_NOTIFY;
    constexpr unsigned map_parts = 0xffu;
    input.xkb_selection = xcb_xkb_select_events_checked(connection, input.keyboard, events,
        (enable ? 0u : events), (enable ? events : 0u), map_parts, (enable ? map_parts : 0u), nullptr).sequence;
    if (!enable) xcb_discard_reply(connection, input.xkb_selection);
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

bool SX11Input::baseline(SWindow& window, const void* const bitmap_data, const void* const position,
    runtime::SInputObservation& observation) noexcept
{
    using namespace runtime::input_control;
    const auto& bitmap = *static_cast<const xcb_query_keymap_reply_t*>(bitmap_data);
    const auto& reply = *static_cast<const xcb_input_xi_query_pointer_reply_t*>(position);
    constexpr unsigned fixed = (sizeof(reply) - 32u) >> 2u;
    if ((bitmap.length != 2u) || (reply.length != (fixed + reply.buttons_len)) ||
        (reply.root != window.x11.root) || !reply.same_screen)
    {
        return false;
    }
    mouse.gap();
    std::memcpy(keys.held, bitmap.keys, sizeof(keys.held));
    xkb_state_update_mask(keys.translation, reply.mods.base, reply.mods.latched, reply.mods.locked,
        0u, 0u, reply.group.effective);
    if (keys.group != reply.group.effective) keys.reset(keys.text_epoch);
    keys.group = reply.group.effective;
    keys.baseline(window.desktop, observation);
    SDesktop& desktop = window.desktop;
    const std::uint32_t* const mask = xcb_input_xi_query_pointer_buttons(&reply);
    for (unsigned i = 0u; i < SDesktop::k_button_slots; ++i)
    {
        desktop.buttons_known[i] = reply.buttons_len != 0u;
        desktop.buttons[i] = desktop.buttons_known[i] && (mask[0] & (1u << k_x11_buttons[i]));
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

static void update_layout(SX11Input& input, SWindow& window, const unsigned group) noexcept
{
    runtime::SDesktopTransaction transaction;
    input.keys.layout(window.desktop, group, transaction);
    if (transaction.count) window.runtime->desktop_observation(transaction);
}

bool SX11Input::refresh_keyboard(SWindow& window, xcb_connection_t* const connection) noexcept
{
    xkb_keymap* const map = xkb_x11_keymap_new_from_device(context, connection, keyboard, XKB_KEYMAP_COMPILE_NO_FLAGS);
    if (!map) return false;
    xkb_state* const current = xkb_x11_state_new_from_device(map, connection, keyboard);
    bool changed{};
    if (!keys.install(current, changed))
    {
        xkb_keymap_unref(map);
        return false;
    }
    xkb_keymap_unref(keymap);
    keymap = map;
    const unsigned group = xkb_state_serialize_layout(current, XKB_STATE_LAYOUT_EFFECTIVE);
    if (changed)
    {
        //  Keep the observed keycode bitmap across a position-name change.
        //  Recover only if the changed controls cannot be applied atomically.
        keys.group = group;
        runtime::SDesktopTransaction transaction;
        if (!keys.reconcile(window.desktop, transaction)) window.runtime->desktop_discontinuity();
        else if (transaction.count) window.runtime->desktop_observation(transaction);
    }
    else update_layout(*this, window, group);
    return true;
}

void SX11Input::drain(SWindow& window) noexcept
{
    runtime::CPlatformRuntime& runtime = *window.runtime;
    (void)runtime.desktop_epoch();
    if ((keys.commit.epoch != runtime.desktop_text_epoch()) || !runtime.desktop_text_enabled())
    {
        keys.reset(runtime.desktop_text_epoch());
        return;
    }
    runtime::SDesktopTransaction scalar;
    scalar.text = scalar.utf32 = true;
    scalar.code_unit = keys.commit.scalars[keys.commit.next++];
    runtime.desktop_observation(scalar);
}

static void key_event(SX11Input& input, SWindow& window, const xcb_input_key_press_event_t& event) noexcept
{
    SX11Keyboard& keys = input.keys;
    const bool repeat = (event.flags & XCB_INPUT_KEY_EVENT_FLAGS_KEY_REPEAT) != 0u;
    if (repeat && !keys.depressed(event.detail))
    {
        return;
    }
    runtime::CPlatformRuntime& runtime = *window.runtime;
    (void)runtime.desktop_epoch();
    if (keys.text_epoch != runtime.desktop_text_epoch()) keys.reset(runtime.desktop_text_epoch());
    //  Both XI2 pre-event state and ordered XKB notifications supply
    //  complete masks. Never advance locks by replaying a physical edge.
    xkb_state_update_mask(keys.translation, event.mods.base, event.mods.latched, event.mods.locked,
        0u, 0u, event.group.effective);
    if (keys.group != event.group.effective) update_layout(input, window, event.group.effective);
    const bool down = event.event_type == XCB_INPUT_KEY_PRESS;
    runtime::SDesktopTransaction transaction;
    keys.physical(window.desktop, event.detail, down, repeat, transaction);
    if (transaction.count) runtime.desktop_observation(transaction);
    if (!down || !runtime.desktop_text_enabled())
    {
        return;
    }
    if (keys.translate(event.detail) == ECommit::overflow) runtime.desktop_text_overflow();
}

void SX11Input::replace_pair(SWindow& window, xcb_connection_t* const connection) noexcept
{
    window.runtime->desktop_discontinuity();
    select_pair(*this, connection, window.x11.client, false);
    const std::uint8_t xi = opcode, xkb = xkb_event;
    release();
    opcode = xi;
    xkb_event = xkb;
    recovering = true;
    step = EStep::keyboard;
    window.attachment = EDesktopAttachment::preparing;
    window.work_pending = true;
}

bool SX11Input::event(SWindow& window, const void* const data, xcb_connection_t* const connection) noexcept
{
    const auto& incoming = *static_cast<const xcb_generic_event_t*>(data);
    if (selection_fence)
    {
        if (x11_before(incoming.full_sequence, xi_selection))
        {
            return true;
        }
        selection_fence = false;
    }
    if (incoming.response_type == xkb_event)
    {
        const auto& notify = *static_cast<const xcb_xkb_state_notify_event_t*>(data);
        if (notify.xkbType == XCB_XKB_NEW_KEYBOARD_NOTIFY)
        {
            const auto& change = *static_cast<const xcb_xkb_new_keyboard_notify_event_t*>(data);
            if ((change.oldDeviceID == keyboard) && (change.deviceID != keyboard))
            {
                replace_pair(window, connection);
                return true;
            }
        }
        if (notify.deviceID != keyboard) return true;
        if ((notify.xkbType == XCB_XKB_MAP_NOTIFY) || (notify.xkbType == XCB_XKB_NAMES_NOTIFY) ||
            (notify.xkbType == XCB_XKB_NEW_KEYBOARD_NOTIFY))
        {
            sample.change(incoming.full_sequence);
            return refresh_keyboard(window, connection);
        }
        if (notify.xkbType == XCB_XKB_STATE_NOTIFY)
        {
            xkb_state_update_mask(keys.translation, notify.baseMods, notify.latchedMods, notify.lockedMods,
                0u, 0u, notify.group);
            if (keys.group != notify.group) update_layout(*this, window, notify.group);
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
        bool replaced{};
        if (!mouse.hierarchy(data, pointer, keyboard, replaced))
        {
            return false;
        }
        if (replaced) replace_pair(window, connection);
        return true;
    }
    if (ge.event_type == XCB_INPUT_DEVICE_CHANGED)
    {
        const auto& change = *static_cast<const xcb_input_device_changed_event_t*>(data);
        if (change.deviceid == keyboard)
        {
            if (change.reason == XCB_INPUT_CHANGE_REASON_DEVICE_CHANGE)
            {
                sample.change(ge.full_sequence);
                return refresh_keyboard(window, connection);
            }
            return true;
        }
        const unsigned source = (change.deviceid == pointer) ? change.sourceid : change.deviceid;
        //  A master can temporarily have no active slave during detach.
        //  Such DeviceChanged events carry source zero and default classes.
        if (!source) mouse.gap();
        return mouse.classes(source, (&change + 1u), change.num_classes, change.length, (source > 1u));
    }
    if ((ge.event_type == XCB_INPUT_ENTER) || (ge.event_type == XCB_INPUT_LEAVE))
    {
        if (!mouse.crossing(window, data, pointer))
        {
            return false;
        }
        const auto& crossing = *static_cast<const xcb_input_enter_event_t*>(data);
        if ((window.capture == ECaptureOperation::held) && (crossing.deviceid == pointer) &&
            (crossing.event == window.x11.client) && (crossing.mode == XCB_INPUT_NOTIFY_MODE_UNGRAB))
        {
            window.runtime->desktop_capture_lost();
            mouse.gap();
        }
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
    if (key)
    {
        if ((device.detail < 8u) || (device.detail > 255u))
        {
            return false;
        }
        if (!(device.flags & XCB_INPUT_KEY_EVENT_FLAGS_KEY_REPEAT)) sample.change(ge.full_sequence);
        if (keys.translation) key_event(*this, window, device);
    }
    else
    {
        runtime::SDesktopTransaction transaction;
        mouse.observe(window.desktop, data, transaction);
        if (transaction.count) window.runtime->desktop_observation(transaction);
    }
    return true;
}

void SX11Input::release() noexcept
{
    keys.release();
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
        }
        release();
        window.attachment = EDesktopAttachment::idle;
        return true;
    }

    const EStep attempt = step;
    const auto finish = [&](const EServiceStatus result, const unsigned protocol_error = 0u)
    {
        if (result != EServiceStatus::success)
        {
            MV_LOG(warning, "Platform X11: desktop attachment failed at step {} status {} protocol error {} recovering {}",
                static_cast<unsigned>(attempt), static_cast<unsigned>(result), protocol_error, recovering);
        }
        window.desktop_status = result;
        window.attachment = EDesktopAttachment::complete;
        if (recovering && (result != EServiceStatus::success)) window.runtime->desktop_failure();
        recovering = false;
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
            const unsigned code = error ? error->error_code : 0u;
            finish(reply_failure(step, code), code);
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
            //  Fence both selections with a fresh class snapshot. This also
            //  covers a source switch between pairing and selection.
            sequence = xcb_input_xi_query_device(connection, pointer).sequence;
            pending = true;
            step = EStep::selection;
            break;
        }
        case EStep::selection:
        {
            xcb_generic_error_t* const xi_error = xcb_request_check(connection, { xi_selection });
            xcb_generic_error_t* const xkb_error = xcb_request_check(connection, { xkb_selection });
            step = EStep::map;
            if (xi_error || xkb_error || !master(data, pointer, XCB_INPUT_DEVICE_TYPE_MASTER_POINTER, keyboard) ||
                !mouse.initial(data))
            {
                const unsigned code = xi_error ? xi_error->error_code : (xkb_error ? xkb_error->error_code : 0u);
                finish(EServiceStatus::native_failure, code);
            }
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
            //  Compose diagnostics can include user-defined commit strings.
            xkb_context_set_log_fn(context, [](xkb_context*, const xkb_log_level, const char* const, va_list) {});
            keymap = xkb_x11_keymap_new_from_device(context, connection, keyboard, XKB_KEYMAP_COMPILE_NO_FLAGS);
            if (!keymap) finish(EServiceStatus::native_failure);
            else step = EStep::state;
            break;
        }
        case EStep::state:
        {
            xkb_state* const current = xkb_x11_state_new_from_device(keymap, connection, keyboard);
            bool changed{};
            if (!keys.install(current, changed))
            {
                finish(EServiceStatus::native_failure);
                break;
            }
            keys.prepare_compose(context);
            finish(EServiceStatus::success);
            break;
        }
    }
    std::free(data);
    return true;
}

}   //  namespace platform::native
#endif
