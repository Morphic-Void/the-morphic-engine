
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    pointer_x11.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    17 Dec 26
//
//  Decode XI2 pointer state and source-specific scroll observations.

#include "platform/platform_defines.hpp"
#if MV_PLATFORM_LINUX
#include "native/x11/input_x11.hpp"
#include <cmath>
#include <cstring>
#include <xcb/xinput.h>

namespace platform::native
{

using namespace runtime::input_control;

static constexpr double k_fraction = 1.0 / 4294967296.0;

void SX11Pointer::gap() noexcept
{
    for (SX11Scroll& source : sources)
    {
        source.horizontal.known = source.vertical.known = false;
    }
}

static void remember(SX11Axis& axis, const xcb_input_fp3232_t value) noexcept
{
    axis.integral = value.integral;
    axis.fraction = value.frac;
    axis.known = true;
}

static void configure(SX11Scroll& source, const xcb_input_scroll_class_t& scroll) noexcept
{
    if ((scroll.number >= 256u) || ((scroll.scroll_type != XCB_INPUT_SCROLL_TYPE_HORIZONTAL) &&
        (scroll.scroll_type != XCB_INPUT_SCROLL_TYPE_VERTICAL)))
    {
        return;
    }
    const double increment = scroll.increment.integral + (scroll.increment.frac * k_fraction);
    if (!std::isfinite(increment) || (increment == 0.0))
    {
        return;
    }
    SX11Axis& axis = (scroll.scroll_type == XCB_INPUT_SCROLL_TYPE_HORIZONTAL) ? source.horizontal : source.vertical;
    const bool preferred = (scroll.flags & XCB_INPUT_SCROLL_FLAGS_PREFERRED) != 0u;
    if (!axis.increment || (preferred && !axis.preferred))
    {
        axis = {};
        axis.increment = increment;
        axis.number = scroll.number;
        axis.preferred = preferred;
    }
}

bool SX11Pointer::classes(const unsigned source, const void* const data, const unsigned count,
    const unsigned words, const bool seed, const EClassPacket packet) noexcept
{
    if (count > 512u) return false;
    if (source && (source < k_sources)) sources[source] = {};
    //  Scroll and valuator classes need not be adjacent or in axis order.
    //  Only an ordered DeviceChanged sample can seed a live axis.
    for (unsigned pass = 0u; pass < (seed ? 2u : 1u); ++pass)
    {
        const auto* cursor = static_cast<const std::uint8_t*>(data);
        unsigned left = words;
        for (unsigned i = 0u; i < count; ++i)
        {
            if (left < 2u) return false;
            const auto& header = *reinterpret_cast<const xcb_input_device_class_t*>(cursor);
            if ((header.len < 2u) || (header.len > left))
            {
                return false;
            }
            const unsigned id = source ? source : header.sourceid;
            if ((id > 1u) && (id < k_sources))
            {
                SX11Scroll& axes = sources[id];
                if (!pass && (header.type == XCB_INPUT_DEVICE_CLASS_TYPE_SCROLL))
                {
                    if (header.len < (sizeof(xcb_input_scroll_class_t) >> 2u))
                    {
                        return false;
                    }
                    configure(axes, *reinterpret_cast<const xcb_input_scroll_class_t*>(cursor));
                }
                if (pass && (header.type == XCB_INPUT_DEVICE_CLASS_TYPE_VALUATOR))
                {
                    if (header.len < (sizeof(xcb_input_valuator_class_t) >> 2u))
                    {
                        return false;
                    }
                    const auto& value = *reinterpret_cast<const xcb_input_valuator_class_t*>(cursor);
                    for (SX11Axis* const axis : { &axes.horizontal, &axes.vertical })
                    {
                        if (axis->increment && (axis->number == value.number)) remember(*axis, value.value);
                    }
                }
            }
            cursor += static_cast<unsigned>(header.len) << 2u;
            left -= header.len;
        }
        if (left)
        {
            //  Xorg sizes XIQueryDevice for a gesture class but omits it
            //  for XI 2.1 clients. Only its zero-filled reservation may
            //  follow the declared classes. DeviceChanged stays exact.
            constexpr std::uint32_t unused_gesture[2]{};
            if ((packet != EClassPacket::pointer_query) || !count || (left != 2u) ||
                std::memcmp(cursor, unused_gesture, sizeof(unused_gesture)))
            {
                return false;
            }
        }
    }
    return true;
}

bool SX11Pointer::initial(const void* const data) noexcept
{
    const auto& reply = *static_cast<const xcb_input_xi_query_device_reply_t*>(data);
    constexpr unsigned fixed = sizeof(xcb_input_xi_device_info_t) >> 2u;
    if ((reply.num_infos != 1u) || (reply.length < fixed))
    {
        return false;
    }
    const auto& info = *xcb_input_xi_query_device_infos_iterator(&reply).data;
    const unsigned offset = fixed + ((info.name_len + 3u) >> 2u);
    if ((info.type != XCB_INPUT_DEVICE_TYPE_MASTER_POINTER) || (reply.length < offset))
    {
        return false;
    }
    const auto* const first = reinterpret_cast<const std::uint8_t*>(&info) + (offset << 2u);
    return classes(0u, first, info.num_classes, (reply.length - offset), false, EClassPacket::pointer_query);
}

bool SX11Pointer::hierarchy(const void* const data, const unsigned pointer, const unsigned keyboard, bool& replaced) noexcept
{
    const auto& event = *static_cast<const xcb_input_hierarchy_event_t*>(data);
    constexpr unsigned words = sizeof(xcb_input_hierarchy_info_t) >> 2u;
    if ((event.num_infos > k_sources) || (event.length != (words * event.num_infos)))
    {
        return false;
    }
    const auto* const devices = xcb_input_hierarchy_infos(&event);
    replaced = false;
    for (unsigned i = 0u; i < event.num_infos; ++i)
    {
        const auto& info = devices[i];
        if (info.flags && (info.deviceid < k_sources)) sources[info.deviceid] = {};
        if ((info.deviceid != pointer) && (info.deviceid != keyboard))
        {
            continue;
        }
        const bool mouse = info.deviceid == pointer;
        const unsigned type = mouse ? XCB_INPUT_DEVICE_TYPE_MASTER_POINTER : XCB_INPUT_DEVICE_TYPE_MASTER_KEYBOARD;
        if (!info.enabled || (info.type != type) || (info.attachment != (mouse ? keyboard : pointer)) ||
            (info.flags & (XCB_INPUT_HIERARCHY_MASK_MASTER_REMOVED | XCB_INPUT_HIERARCHY_MASK_DEVICE_DISABLED)))
        {
            replaced = true;
        }
    }
    return true;
}

bool SX11Pointer::crossing(const SWindow& window, const void* const data, const unsigned pointer) noexcept
{
    const auto& event = *static_cast<const xcb_input_enter_event_t*>(data);
    constexpr unsigned fixed = (sizeof(event) - sizeof(xcb_ge_generic_event_t)) >> 2u;
    if ((event.length < fixed) || (event.length != (fixed + event.buttons_len)))
    {
        return false;
    }
    //  Grab and ungrab crossings can delimit a delivery gap too. Only a
    //  confirmed Morphic grab guarantees continued outside-client motion.
    if ((window.capture != ECaptureOperation::held) && (event.deviceid == pointer) && (event.event == window.x11.client))
    {
        gap();
    }
    return true;
}

static float movement(SX11Axis& axis, const xcb_input_key_press_event_t& event) noexcept
{
    const unsigned word = axis.number >> 5u;
    if (!axis.increment || (word >= event.valuators_len))
    {
        return 0.0f;
    }
    const std::uint32_t* const mask = xcb_input_key_press_valuator_mask(&event);
    const std::uint32_t bit = 1u << (axis.number & 31u);
    if (!(mask[word] & bit)) return 0.0f;
    unsigned index{};
    for (unsigned i = 0u; i <= word; ++i)
    {
        std::uint32_t bits = (i == word) ? (mask[i] & (bit - 1u)) : mask[i];
        while (bits)
        {
            bits &= bits - 1u;
            ++index;
        }
    }
    const xcb_input_fp3232_t value = xcb_input_key_press_axisvalues(&event)[index];
    //  Subtract integral and fractional parts separately. Converting both
    //  absolute values to double first can lose a small movement near INT_MAX.
    const double difference = (static_cast<double>(value.integral) - axis.integral) +
        ((static_cast<double>(value.frac) - axis.fraction) * k_fraction);
    const bool known = axis.known;
    remember(axis, value);
    const float delta = static_cast<float>(difference / axis.increment);
    if (!known || !std::isfinite(delta))
    {
        return 0.0f;
    }
    return delta;
}

void SX11Pointer::observe(SDesktop& desktop, const void* const data, runtime::SDesktopTransaction& transaction) noexcept
{
    const auto& event = *static_cast<const xcb_input_key_press_event_t*>(data);
    const bool motion = event.event_type == XCB_INPUT_MOTION;
    const bool down = event.event_type == XCB_INPUT_BUTTON_PRESS;
    const bool emulated = (event.flags & XCB_INPUT_POINTER_EVENT_FLAGS_POINTER_EMULATED) != 0u;
    SX11Scroll* const axes = (event.sourceid < k_sources) ? &sources[event.sourceid] : nullptr;
    float horizontal{}, vertical{};
    if (motion && axes)
    {
        horizontal = movement(axes->horizontal, event);
        vertical = -movement(axes->vertical, event);
        //  Legacy wheel presses can also produce emulated valuators.
        if (emulated) horizontal = vertical = 0.0f;
    }
    if (!motion && (event.detail >= 4u) && (event.detail <= 7u))
    {
        const bool y = event.detail <= 5u;
        if (!down || (emulated && axes && (y ? axes->vertical.increment : axes->horizontal.increment)))
        {
            return;
        }
        if (y) vertical = (event.detail == 4u) ? 1.0f : -1.0f;
        else horizontal = (event.detail == 7u) ? 1.0f : -1.0f;
    }
    const std::uint32_t* const mask = xcb_input_key_press_button_mask(&event);
    unsigned button{};
    for (unsigned i = 0u; i < SDesktop::k_button_slots; ++i)
    {
        const bool changed = !motion && (event.detail == k_x11_buttons[i]);
        if (!changed && !event.buttons_len)
        {
            continue;
        }
        const bool pressed = changed ? down : ((mask[0] & (1u << k_x11_buttons[i])) != 0u);
        const unsigned code = k_first_mouse_button + i;
        if (changed) button = code;
        if (changed || !desktop.buttons_known[i] || (desktop.buttons[i] != pressed))
        {
            //  A mask can repair a missed release but cannot invent a click.
            transaction.controls[transaction.count++] = { code, (pressed ? 1.0f : 0.0f), 0.0f, false, !changed };
        }
        desktop.buttons[i] = pressed;
        desktop.buttons_known[i] = true;
    }
    desktop.position_known = true;
    desktop.x = static_cast<float>(event.event_x) / 65536.0f;
    desktop.y = static_cast<float>(event.event_y) / 65536.0f;
    transaction.controls[transaction.count++] = { k_mouse_position, desktop.x, desktop.y };
    input::SActionInputV1& raw = transaction.raw[transaction.raw_count++];
    if ((horizontal != 0.0f) || (vertical != 0.0f))
    {
        transaction.controls[transaction.count++] = { k_mouse_wheel, horizontal, vertical };
        raw.kind = input::EActionKind::wheel;
        raw.subject = k_mouse_wheel;
        const input::SWheelInput payload{ desktop.x, desktop.y, horizontal, vertical, x11_state(desktop) };
        std::memcpy(raw.payload, &payload, sizeof(payload));
    }
    else
    {
        raw.kind = button ? input::EActionKind::button : input::EActionKind::pointer;
        raw.subject = button ? button : k_mouse_position;
        const input::SPointerInput payload{ desktop.x, desktop.y, x11_state(desktop) };
        std::memcpy(raw.payload, &payload, sizeof(payload));
    }
}

}   //  namespace platform::native
#endif
