
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    evdev_layout.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    19 Dec 26
//
//  Select complete USB gamepad layouts and translate physical positions.

#include "platform/platform_defines.hpp"
#if MV_PLATFORM_LINUX
#include "native/evdev/evdev.hpp"
#include <algorithm>
#include <cstring>

namespace platform::native
{

bool evdev_axis(const SEvdevLayout& layout, const unsigned code) noexcept
{
    return (code <= ABS_RZ) || (layout.hat && ((code == ABS_HAT0X) || (code == ABS_HAT0Y)));
}

bool select_evdev_layout(SEvdevDevice& device) noexcept
{
    const input_id& id = device.id;
    if (id.bustype != BUS_USB) return false;
    const bool xbox = (id.vendor == 0x045e) && ((id.product == 0x02ea) || (id.product == 0x0b12)) &&
        !std::strcmp(device.driver, "xpad");
    const bool dualsense = (id.vendor == 0x054c) && (id.product == 0x0ce6) && !std::strcmp(device.driver, "playstation");
    if (!xbox && !dualsense)
    {
        return false;
    }

    //  xpad uses Xbox labels. BTN_X aliases BTN_NORTH in the Linux ABI,
    //  whereas the DualSense driver uses positional names.
    SEvdevLayout layout;
    const int buttons[]{ BTN_SOUTH, BTN_EAST, (xbox ? BTN_X : BTN_WEST), (xbox ? BTN_Y : BTN_NORTH),
        BTN_TL, BTN_TR, BTN_THUMBL, BTN_THUMBR, BTN_DPAD_UP, BTN_DPAD_DOWN, BTN_DPAD_LEFT, BTN_DPAD_RIGHT,
        BTN_START, BTN_SELECT };
    layout.hat = !device.keys.has(BTN_DPAD_UP) || !device.keys.has(BTN_DPAD_DOWN) ||
        !device.keys.has(BTN_DPAD_LEFT) || !device.keys.has(BTN_DPAD_RIGHT);
    for (unsigned i = 0u; i < 14u; ++i)
    {
        if (layout.hat && (i >= 8u) && (i < 12u))
        {
            continue;
        }
        if (!device.keys.has(buttons[i])) return false;
        layout.buttons[i] = buttons[i];
    }

    for (unsigned code = 0u; code <= ABS_HAT0Y; ++code)
    {
        if (!evdev_axis(layout, code)) continue;
        const input_absinfo& range = device.ranges[code];
        if (!device.axes.has(code) || (range.minimum >= range.maximum))
        {
            return false;
        }
        if ((code == ABS_Z) || (code == ABS_RZ))
        {
            continue;
        }
        if (code >= ABS_HAT0X)
        {
            if ((range.minimum != -1) || (range.maximum != 1))
            {
                return false;
            }
            continue;
        }
        if (dualsense && (range.minimum != 0))
        {
            return false;
        }
        const int centre = xbox ? 0 : static_cast<int>((static_cast<std::int64_t>(range.maximum) + 1) >> 1);
        if ((range.minimum >= centre) || (range.maximum <= centre))
        {
            return false;
        }
        layout.centre[code] = centre;
    }
    device.layout = layout;
    return true;
}

static float axis(const SEvdevDevice& device, const unsigned code) noexcept
{
    const input_absinfo& range = device.ranges[code];
    const int value = std::clamp(device.reports.current.axes[code], range.minimum, range.maximum);
    const double centre = ((code == ABS_Z) || (code == ABS_RZ)) ? range.minimum : device.layout.centre[code];
    const double span = (value < centre) ? (centre - range.minimum) : (range.maximum - centre);
    return static_cast<float>((value - centre) / span);
}

void map_evdev(const SEvdevDevice& device, SControllerReading& reading) noexcept
{
    const SEvdevValues& values = device.reports.current;
    reading.buttons = 0u;
    for (unsigned i = 0u; i < 14u; ++i)
    {
        const unsigned code = device.layout.buttons[i];
        if (code && values.keys.has(code)) reading.buttons |= 1u << i;
    }
    if (device.layout.hat)
    {
        if (values.axes[ABS_HAT0Y] < 0) reading.buttons |= 1u << 8u;
        if (values.axes[ABS_HAT0Y] > 0) reading.buttons |= 1u << 9u;
        if (values.axes[ABS_HAT0X] < 0) reading.buttons |= 1u << 10u;
        if (values.axes[ABS_HAT0X] > 0) reading.buttons |= 1u << 11u;
    }
    reading.left_x = axis(device, ABS_X);
    reading.left_y = -axis(device, ABS_Y);
    reading.right_x = axis(device, ABS_RX);
    reading.right_y = -axis(device, ABS_RY);
    reading.left_trigger = axis(device, ABS_Z);
    reading.right_trigger = axis(device, ABS_RZ);
}

}   //  namespace platform::native
#endif
