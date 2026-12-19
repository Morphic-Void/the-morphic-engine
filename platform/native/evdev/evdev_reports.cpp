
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

//  The shared loop has already granted the first operation. Recheck the
//  original slice before every further evdev read or query in this turn.
struct SEvdevGrant
{
    const SControllers& source;
    bool started{}, yielded{};

    bool take() noexcept
    {
        if (!started)
        {
            started = true;
            return true;
        }
        std::uint64_t now{};
        yielded = (source.clock.read(now).code != threading::EWaitError::none) ||
            (now < source.slice_start) || ((now - source.slice_start) >= source.slice_budget);
        return !yielded;
    }
};

static int sample(const SEvdevApi& api, const SEvdevDevice& device, SEvdevValues& values,
    unsigned& query, SEvdevGrant* const grant) noexcept
{
    if (!query)
    {
        if (grant && !grant->take())
        {
            return EINTR;
        }
        const int bytes = api.query(device.fd, EVIOCGKEY(sizeof(values.keys)), &values.keys);
        if (bytes < 0) return errno;
        for (const unsigned code : device.layout.buttons)
        {
            if ((code >> 3u) >= static_cast<unsigned>(bytes))
            {
                return EPROTO;
            }
        }
        ++query;
    }
    for (; query <= (ABS_HAT0Y + 1u); ++query)
    {
        const unsigned code = query - 1u;
        if (!evdev_axis(device.layout, code)) continue;
        const input_absinfo& range = device.ranges[code];
        input_absinfo value = range;
        if (grant)
        {
            if (!grant->take()) return EINTR;
            if (api.query(device.fd, EVIOCGABS(code), &value) < 0)
            {
                return errno;
            }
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
    return 0;
}

int sample_evdev_open(const SEvdevApi& api, SEvdevDevice& device) noexcept
{
    //  Discovery has already queried the axes individually in dispatch.
    unsigned query = 0u;
    return sample(api, device, device.reports.current, query, nullptr);
}

static int fill(const SEvdevApi& api, SEvdevDevice& device, SEvdevGrant& grant) noexcept
{
    if (!grant.take()) return EINTR;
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
    if ((error == EINTR) || (error == EAGAIN))
    {
        return EControllerRead::empty;
    }
    return EControllerRead::disconnected;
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

//  Discard all staged controls and unread records. Only the framing of
//  a split packet matters until its remaining bytes reach SYN_REPORT.
void invalidate_evdev(SEvdevReports& reports) noexcept
{
    if (reports.next < reports.count) reports.partial = !boundary(reports.events[reports.count - 1u]);
    reports.next = reports.count = 0u;
    reports.current = reports.packet = {};
    reports.baseline = {};
    reports.request = {};
    reports.recovering = false;
    reports.stalled = false;
    reports.recovery_start = 0u;
}

static bool dropped(const input_event& event) noexcept
{
    return (event.type == EV_SYN) && (event.code == SYN_DROPPED);
}

static void apply(const SEvdevLayout& layout, SEvdevValues& values, const input_event& event) noexcept
{
    if ((event.type == EV_KEY) && ((event.value == 0) || (event.value == 1)))
    {
        values.keys.set(event.code, (event.value == 1));
    }
    else if ((event.type == EV_ABS) && evdev_axis(layout, event.code))
    {
        values.axes[event.code] = event.value;
    }
}

static bool consistent(const SEvdevDevice& device, const SEvdevValues& first, const SEvdevValues& second) noexcept
{
    for (const unsigned code : device.layout.buttons)
    {
        if (code && (first.keys.has(code) != second.keys.has(code)))
        {
            return false;
        }
    }
    for (unsigned code = 0u; code <= ABS_HAT0Y; ++code)
    {
        if (!evdev_axis(device.layout, code)) continue;
        //  Concurrent reports can replace both valid query results. An
        //  invalid replacement cannot establish a neutral baseline.
        const input_absinfo& range = device.ranges[code];
        const int value = second.axes[code];
        if ((value != first.axes[code]) || (value < range.minimum) || (value > range.maximum))
        {
            return false;
        }
    }
    return true;
}

static EControllerRead recover(const SEvdevApi& api, SEvdevClock& clock, SEvdevDevice& device,
    SControllerReading& reading, bool& pending, SEvdevGrant& grant) noexcept
{
    using EStage = SEvdevBaseline::EStage;
    SEvdevReports& reports = device.reports;
    SEvdevBaseline& baseline = reports.baseline;
    if (baseline.stage == EStage::drain)
    {
        //  Drain one batch of old history and check for more in the same
        //  attempt. A report on every pump need not starve the sample.
        int error = fill(api, device, grant);
        if (!error)
        {
            while (reports.next < reports.count)
            {
                const input_event& event = reports.events[reports.next++];
                reports.partial = !boundary(event);
                if (dropped(event) && reports.recovering)
                {
                    return EControllerRead::history_lost;
                }
            }
            error = fill(api, device, grant);
            if (!error)
            {
                pending = true;
                return EControllerRead::empty;
            }
        }
        if ((error != EAGAIN) || reports.partial)
        {
            return unavailable(error, pending);
        }
        baseline.stage = EStage::first;
    }

    //  A key query can flush queued changes. Corroborate every control
    //  before committing either candidate, including across budget stops.
    while ((baseline.stage == EStage::first) || (baseline.stage == EStage::second))
    {
        const bool first = baseline.stage == EStage::first;
        const int error = sample(api, device, (first ? baseline.first : baseline.second), baseline.query, &grant);
        if (error)
        {
            if ((error == ENODEV) || (error == ENXIO) || (error == EBADF) || (error == EACCES) || (error == EPERM))
            {
                return EControllerRead::disconnected;
            }
            return EControllerRead::empty;
        }
        baseline.query = 0u;
        baseline.stage = first ? EStage::second : EStage::fold;
    }

    //  Fold at most one concurrent batch into both copies. A second batch
    //  invalidates this attempt. Never publish at an undrained boundary.
    int error = fill(api, device, grant);
    if (!error && (baseline.stage == EStage::fold))
    {
        while (reports.next < reports.count)
        {
            const input_event& event = reports.events[reports.next++];
            reports.partial = !boundary(event);
            if (dropped(event))
            {
                return EControllerRead::history_lost;
            }
            if (reports.partial)
            {
                apply(device.layout, baseline.first, event);
                apply(device.layout, baseline.second, event);
            }
            else if (!report_time(api, clock, reports, event, baseline.time))
            {
                return EControllerRead::history_lost;
            }
        }
        baseline.stage = EStage::verify;
        error = fill(api, device, grant);
    }
    if (!error)
    {
        pending = true;
        return EControllerRead::empty;
    }
    if (error != EAGAIN) return unavailable(error, pending);
    if (reports.partial || !consistent(device, baseline.first, baseline.second))
    {
        return EControllerRead::empty;
    }
    reading.time_valid = baseline.stage == EStage::verify;
    reading.time_ns = baseline.time;
    reports.packet = baseline.second;
    return publish(device, reading, pending);
}

EControllerRead read_evdev(const SEvdevApi& api, SEvdevClock& clock, SEvdevDevice& device,
    const bool baseline, SControllerReading& reading, SControllers& source) noexcept
{
    SEvdevReports& reports = device.reports;
    SEvdevGrant grant{ source };
    bool& pending = source.work_pending;
    if (clock.failed || clock.reset || reports.reset)
    {
        pending = true;
        return EControllerRead::empty;
    }
    reading = {};
    reading.time_valid = false;
    if (baseline)
    {
        const bool continuing = reports.recovering;
        if (!continuing) reports.recovery_start = clock.last;
        bool runnable = false;
        const EControllerRead result = recover(api, clock, device, reading, runnable, grant);
        //  The finite query sequence can advance by one call on even the
        //  smallest grant. Only a budget stop retains a candidate.
        if (grant.yielded && (reports.baseline.stage != SEvdevBaseline::EStage::drain))
        {
            reports.recovering = true;
            pending = true;
            return EControllerRead::empty;
        }
        reports.baseline = {};
        if ((result == EControllerRead::reading) || (result == EControllerRead::disconnected))
        {
            reports.recovering = reports.stalled = false;
            return result;
        }
        reports.recovering = true;
        if (clock.reset || clock.failed || reports.reset)
        {
            pending = true;
            return EControllerRead::empty;
        }
        //  A second loss or a prolonged inability to sample is observable
        //  once behind this barrier. Keep the claim and retry on normal Host
        //  opportunities without demanding immediate service indefinitely.
        if (reports.stalled) return EControllerRead::empty;
        if ((result == EControllerRead::history_lost) ||
            ((clock.last - reports.recovery_start) > k_controller_history_age_ns))
        {
            reports.stalled = true;
            return EControllerRead::history_lost;
        }
        //  Allow one immediate continuation for a buffered batch. An
        //  inexhaustible queue must yield to the normal service cadence.
        pending = pending || (runnable && !continuing);
        return EControllerRead::empty;
    }

    const int error = fill(api, device, grant);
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
            return publish(device, reading, pending);
        }
        if (dropped(event))
        {
            return EControllerRead::history_lost;
        }
        apply(device.layout, reports.packet, event);
    }
    //  Keep the partial copy. If the slice ran out, defer the one
    //  lookahead to the next turn. EAGAIN then clears immediate work.
    const int more = fill(api, device, grant);
    if (more) return unavailable(more, pending);
    pending = true;
    return EControllerRead::empty;
}

}   //  namespace platform::native
#endif
