
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    evdev_reports.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    19 Dec 26
//
//  Assemble ordered evdev reports and acquire action-free current state.

#include "platform/platform_defines.hpp"
#if MV_PLATFORM_LINUX
#include "native/evdev/evdev.hpp"
#include <cerrno>

namespace platform::native
{

static bool nanoseconds(const std::int64_t seconds, const std::int64_t nanos, std::uint64_t& result) noexcept
{
    constexpr std::uint64_t k_second = 1000000000u;
    if ((seconds < 0) || (nanos < 0) || (nanos >= static_cast<std::int64_t>(k_second)) ||
        (static_cast<std::uint64_t>(seconds) > ((UINT64_MAX - nanos) / k_second)))
    {
        return false;
    }
    result = (static_cast<std::uint64_t>(seconds) * k_second) + nanos;
    return true;
}

void sample_evdev_clock(const SEvdevApi& api, SEvdevClock& clock) noexcept
{
    timespec time{};
    std::uint64_t now{};
    if (api.time(CLOCK_MONOTONIC, &time) || !nanoseconds(time.tv_sec, time.tv_nsec, now))
    {
        clock.failed = true;
        return;
    }
    if (now < clock.last) clock.reset = true;
    clock.last = now;
}

int sample_evdev(const SEvdevApi& api, SEvdevDevice& device, const bool opening) noexcept
{
    SEvdevValues values;
    const int bytes = api.query(device.fd, EVIOCGKEY(sizeof(values.keys)), &values.keys);
    if (bytes < 0) return errno;
    for (const unsigned code : device.layout.buttons)
    {
        if ((code >> 3u) >= static_cast<unsigned>(bytes))
        {
            return EPROTO;
        }
    }
    for (unsigned code = 0u; code <= ABS_HAT0Y; ++code)
    {
        if (!evdev_axis(device.layout, code)) continue;
        const input_absinfo& range = device.ranges[code];
        input_absinfo value = range;
        if (!opening && (api.query(device.fd, EVIOCGABS(code), &value) < 0))
        {
            return errno;
        }
        if ((value.minimum != range.minimum) || (value.maximum != range.maximum))
        {
            return ESTALE;
        }
        if ((value.value < range.minimum) || (value.value > range.maximum))
        {
            return ERANGE;
        }
        values.axes[code] = value.value;
    }
    device.reports.packet = values;
    return 0;
}

static int fill(const SEvdevApi& api, SEvdevDevice& device) noexcept
{
    SEvdevReports& reports = device.reports;
    if (reports.next < reports.count) return 0;
    const ssize_t bytes = api.read(device.fd, reports.events, sizeof(reports.events));
    if (bytes < 0) return errno;
    if (!bytes || (static_cast<std::size_t>(bytes) > sizeof(reports.events)) || (bytes % sizeof(input_event)))
    {
        return EIO;
    }
    reports.next = 0u;
    reports.count = static_cast<unsigned>(bytes / sizeof(input_event));
    return 0;
}

static bool boundary(const input_event& event) noexcept
{
    return (event.type == EV_SYN) && (event.code == SYN_REPORT);
}

static EControllerRead unavailable(const int error, bool& pending) noexcept
{
    if (error == EINTR) pending = true;
    if ((error == EINTR) || (error == EAGAIN) || (error == ERANGE))
    {
        return EControllerRead::empty;
    }
    return EControllerRead::disconnected;
}

//  Invalidation discards pending packets, including the tail of a split
//  report. Finish the drain before EVIOCGKEY can remove queued key events.
static int discard(const SEvdevApi& api, SEvdevDevice& device, bool& pending) noexcept
{
    SEvdevReports& reports = device.reports;
    const int error = fill(api, device);
    if (error == EAGAIN)
    {
        return reports.partial ? EAGAIN : 0;
    }
    if (error) return error;
    reports.partial = !boundary(reports.events[reports.count - 1u]);
    reports.next = reports.count;
    pending = true;
    return EAGAIN;
}

static bool report_time(const SEvdevApi& api, SEvdevClock& clock, SEvdevReports& reports,
    const input_event& event, std::uint64_t& time) noexcept
{
    const std::int64_t micros = event.input_event_usec;
    if ((micros < 0) || (micros >= 1000000) || !nanoseconds(event.input_event_sec, (micros * 1000), time))
    {
        return false;
    }
    sample_evdev_clock(api, clock);
    if (time < reports.last_report) reports.reset = true;
    if (clock.failed || clock.reset || reports.reset || (time > clock.last))
    {
        return false;
    }
    reports.last_report = time;
    return (clock.last - time) <= k_controller_history_age_ns;
}

static EControllerRead publish(SEvdevDevice& device, SControllerReading& reading, bool& pending) noexcept
{
    SEvdevReports& reports = device.reports;
    if (reports.ordinal == UINT64_MAX)
    {
        reports.reset = true;
        pending = true;
        return EControllerRead::empty;
    }
    reports.current = reports.packet;
    reading.ordinal = ++reports.ordinal;
    map_evdev(device, reading);
    return EControllerRead::reading;
}

EControllerRead read_evdev(const SEvdevApi& api, SEvdevClock& clock, SEvdevDevice& device,
    const bool baseline, SControllerReading& reading, bool& pending) noexcept
{
    SEvdevReports& reports = device.reports;
    if (clock.failed || clock.reset || reports.reset)
    {
        pending = true;
        return EControllerRead::empty;
    }
    reading = {};
    reading.time_valid = false;
    if (baseline)
    {
        //  A sample attempt never survives a yield. Re-query all controls
        //  together on retry, including consecutive requests for this file.
        int error = discard(api, device, pending);
        if (!error) error = sample_evdev(api, device, false);
        if (error) return unavailable(error, pending);
    }

    const int error = fill(api, device);
    if (baseline && (error == EAGAIN))
    {
        return publish(device, reading, pending);
    }
    if (error) return unavailable(error, pending);
    while (reports.next < reports.count)
    {
        const input_event& event = reports.events[reports.next++];
        reports.partial = !boundary(event);
        if (!reports.partial)
        {
            if (!report_time(api, clock, reports, event, reading.time_ns))
            {
                if (clock.failed || clock.reset || reports.reset)
                {
                    pending = true;
                    return EControllerRead::empty;
                }
                return EControllerRead::history_lost;
            }
            reading.time_valid = true;
            if (!baseline)
            {
                return publish(device, reading, pending);
            }
        }
        else if ((event.type == EV_SYN) && (event.code == SYN_DROPPED))
        {
            return EControllerRead::history_lost;
        }
        else if ((event.type == EV_KEY) && ((event.value == 0) || (event.value == 1)))
        {
            reports.packet.keys.set(event.code, (event.value == 1));
        }
        else if ((event.type == EV_ABS) && evdev_axis(device.layout, event.code))
        {
            reports.packet.axes[event.code] = event.value;
        }
    }
    if (baseline && !reports.partial)
    {
        //  Fold complete reports concurrent with the queries without edges.
        //  An unfinished sample cannot escape into normal delivery.
        const int more = fill(api, device);
        if (more == EAGAIN)
        {
            return publish(device, reading, pending);
        }
        if (more) return unavailable(more, pending);
    }
    pending = true;
    return EControllerRead::empty;
}

}   //  namespace platform::native
#endif
