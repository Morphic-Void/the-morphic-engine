
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    controllers_evdev.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    19 Dec 26
//
//  Host-pumped Linux controller discovery and exclusive native file ownership.

#include "platform/platform_defines.hpp"
#if MV_PLATFORM_LINUX
#include "native/evdev/evdev.hpp"
#include "runtime/platform_runtime.hpp"
#include <cerrno>
#include <charconv>
#include <cstring>
#include <fcntl.h>
#include <iterator>
#include <sys/ioctl.h>
#include <unistd.h>

namespace platform::native
{

enum class EScan { idle, begin, next, inspect, open, identify, ranges, admit, reconcile, finish };

struct SEvdev
{
    explicit SEvdev(const SEvdevApi& calls) noexcept : api{ calls } {}
    SEvdev(const SEvdev&) = delete;
    SEvdev& operator=(const SEvdev&) = delete;
    ~SEvdev() noexcept
    {
        if (directory) (void)api.close_directory(directory);
        if (pending.fd >= 0) (void)api.close(pending.fd);
        for (const SEvdevDevice& device : devices)
        {
            if (device.fd >= 0) (void)api.close(device.fd);
        }
    }

    const SEvdevApi api;
    SEvdevDevice devices[input::k_device_capacity];
    SEvdevDevice pending;
    SEvdevClock clock;
    DIR* directory{};
    EScan scan{ EScan::begin };
    std::uint64_t next_instance{ 1u }, last_scan{};
    unsigned cursor{};
    int diagnostic{};
    bool ready{}, rescan{}, checked{}, eligible{ true };
};

SControllers::SControllers() noexcept = default;
SControllers::~SControllers() noexcept = default;

static bool destroy(SControllers& source) noexcept
{
    source.evdev.reset();
    source.state = nullptr;
    source.work_pending = false;
    return true;
}

bool initialise_evdev(SControllers& source, const SEvdevApi& api) noexcept
{
    if (source.state || source.evdev)
    {
        source.error = EALREADY;
        return false;
    }
    if (!source.evdev.emplace(api))
    {
        source.error = ENOMEM;
        return false;
    }
    source.state = &*source.evdev;
    source.work_pending = true;
    return true;
}

static bool initialise(SControllers& source) noexcept
{
    const SEvdevApi api{ &opendir, &readdir, &closedir, &lstat, &fstat,
        [](const char* const path, const int flags) noexcept { return ::open(path, flags); },
        &close, &read, &readlink,
        [](const int fd, const unsigned long query, void* const value) noexcept { return ioctl(fd, query, value); },
        &poll, &clock_gettime };
    return initialise_evdev(source, api);
}

static void fail(SControllers& source, const int error) noexcept
{
    source.error = error;
    source.runtime->controller_backend((source.evdev->ready ? input::EControllerBackend::failed :
        input::EControllerBackend::unavailable), source.error);
    (void)destroy(source);
}

static unsigned priority(const int error) noexcept
{
    switch (error)
    {
        case EACCES: return 3u;
        case EPERM: return 2u;
        case ENODATA: return 1u;
        default: return 0u;
    }
}

static void diagnostic(SEvdev& state, const int error) noexcept
{
    //  Break ties by errno to keep the aggregate stable across directory order.
    int& current = state.diagnostic;
    if (!current || (priority(error) > priority(current)) || ((priority(error) == priority(current)) && (error < current)))
    {
        current = error;
    }
}

static void retire(SEvdev& state, SEvdevDevice& device) noexcept
{
    (void)state.api.close(device.fd);
    device = {};
    state.rescan = true;
}

static void depart(SControllers& source, SEvdevDevice& device) noexcept
{
    source.runtime->controller_departed(device.info.device);
    retire(*source.evdev, device);
}

static int check_clock(SControllers& source) noexcept
{
    SEvdev& state = *source.evdev;
    sample_evdev_clock(state.api, state.clock);
    if (state.clock.failed) return EIO;
    for (SEvdevDevice& device : state.devices)
    {
        if ((device.fd < 0) || (!state.clock.reset && !device.reports.reset))
        {
            continue;
        }
        if (device.info.clock_epoch == UINT64_MAX)
        {
            return EOVERFLOW;
        }
        ++device.info.clock_epoch;
        invalidate_evdev(device.reports);
        device.reports.reset = false;
        device.reports.ordinal = device.reports.last_report = 0u;
        source.runtime->controller_arrived(device.info);
    }
    state.clock.reset = false;
    return 0;
}

//  Poll the old files before using any buffered data. Device numbers, path,
//  descriptor and model can all be reused between two service opportunities.
static int check_live(SControllers& source) noexcept
{
    SEvdev& state = *source.evdev;
    pollfd files[input::k_device_capacity]{};
    bool any = false;
    for (unsigned i = 0u; i < input::k_device_capacity; ++i)
    {
        files[i].fd = state.devices[i].fd;
        if (files[i].fd >= 0) any = true;
    }
    if (!any) return 0;
    if (state.api.poll(files, input::k_device_capacity, 0) < 0)
    {
        return errno;
    }
    for (unsigned i = 0u; i < input::k_device_capacity; ++i)
    {
        if (files[i].revents & (POLLHUP | POLLERR | POLLNVAL))
        {
            depart(source, state.devices[i]);
        }
    }
    return 0;
}

static bool event_number(const char* const name, unsigned& number) noexcept
{
    if (std::strncmp(name, "event", 5u)) return false;
    const char* const begin = name + 5;
    if ((begin[0] == '0') && begin[1])
    {
        return false;
    }
    const char* const end = begin + std::strlen(begin);
    const auto result = std::from_chars(begin, end, number);
    return (result.ec == std::errc{}) && (result.ptr == end);
}

static int inspect(SControllers& source) noexcept
{
    SEvdev& state = *source.evdev;
    SEvdevDevice& pending = state.pending;
    const int error = evdev_status(state.api, pending.event, pending.node);
    if (error == EINTR) return EINTR;
    if (error && (error != ENOENT))
    {
        return ENODATA;
    }
    bool full = true;
    for (SEvdevDevice& device : state.devices)
    {
        if ((device.fd >= 0) && (device.event == pending.event))
        {
            if (!error && same_evdev_node(device.node, pending.node))
            {
                device.seen = true;
                state.scan = EScan::next;
                return 0;
            }
            depart(source, device);
        }
        if (device.fd < 0) full = false;
    }
    if (error || !S_ISCHR(pending.node.st_mode))
    {
        state.scan = EScan::next;
        return 0;
    }
    bool candidate{};
    const int classified = evdev_candidate(state.api, pending, candidate);
    if (classified) return classified;
    if (candidate && full) source.runtime->controller_overflow();
    state.scan = (candidate && !full) ? EScan::open : EScan::next;
    return 0;
}

static int ranges(SEvdev& state) noexcept
{
    constexpr unsigned codes[]{ ABS_X, ABS_Y, ABS_Z, ABS_RX, ABS_RY, ABS_RZ, ABS_HAT0X, ABS_HAT0Y };
    SEvdevDevice& pending = state.pending;
    const unsigned code = codes[state.cursor];
    if (pending.axes.has(code) && (state.api.query(pending.fd, EVIOCGABS(code), &pending.ranges[code]) < 0))
    {
        return errno;
    }
    if (++state.cursor == std::size(codes)) state.scan = EScan::admit;
    return 0;
}

static int admit(SControllers& source) noexcept
{
    SEvdev& state = *source.evdev;
    SEvdevDevice& pending = state.pending;
    pending.info.eligible = select_evdev_layout(pending);
    if (pending.info.eligible)
    {
        const int sampled = sample_evdev_open(state.api, pending);
        if (sampled) return sampled;
    }
    struct stat current{};
    const int error = evdev_status(state.api, pending.event, current);
    if (error) return error;
    if (!same_evdev_node(current, pending.node))
    {
        return ESTALE;
    }
    pollfd file{ pending.fd, 0, 0 };
    if (state.api.poll(&file, 1u, 0) < 0) return errno;
    if (file.revents & (POLLHUP | POLLERR | POLLNVAL))
    {
        return ENODEV;
    }

    for (SEvdevDevice& device : state.devices)
    {
        if (device.fd >= 0) continue;
        pending.info.device = state.next_instance++;
        pending.info.clock_domain = pending.info.device;
        pending.seen = true;
        device = pending;
        pending = {};
        source.runtime->controller_arrived(device.info);
        state.scan = EScan::next;
        return 0;
    }
    source.runtime->controller_overflow();
    return ENOSPC;
}

static int probe(SControllers& source) noexcept
{
    SEvdev& state = *source.evdev;
    switch (state.scan)
    {
        case EScan::inspect:
        {
            return inspect(source);
        }
        case EScan::open:
        {
            const int error = open_evdev(state.api, state.pending);
            if (!error) state.scan = EScan::identify;
            return error;
        }
        case EScan::identify:
        {
            const int error = identify_evdev(state.api, state.pending);
            if (!error)
            {
                state.cursor = 0u;
                state.scan = EScan::ranges;
            }
            return error;
        }
        case EScan::ranges:
        {
            return ranges(state);
        }
        case EScan::admit:
        {
            return admit(source);
        }
        default:
        {
            return EINVAL;
        }
    }
}

//  A directory cursor is not a snapshot. Even a complete pass can miss a
//  still-live entry under churn. Verify omissions directly before departure.
static int reconcile(SControllers& source) noexcept
{
    SEvdev& state = *source.evdev;
    while (state.cursor < input::k_device_capacity)
    {
        SEvdevDevice& device = state.devices[state.cursor];
        if ((device.fd >= 0) && !device.seen)
        {
            struct stat current{};
            const int error = evdev_status(state.api, device.event, current);
            if (error == EINTR) return error;
            if ((error == ENOENT) || (!error && !same_evdev_node(current, device.node)))
            {
                depart(source, device);
            }
            else if (error) diagnostic(state, ENODATA);
            ++state.cursor;
            return 0;
        }
        ++state.cursor;
    }
    state.scan = EScan::finish;
    return 0;
}

static int advance(SControllers& source, const std::uint64_t now) noexcept
{
    SEvdev& state = *source.evdev;
    switch (state.scan)
    {
        case EScan::begin:
        {
            state.directory = state.api.open_directory("/dev/input");
            if (!state.directory && (errno != ENOENT))
            {
                return errno;
            }
            for (SEvdevDevice& device : state.devices) device.seen = false;
            state.diagnostic = 0;
            state.rescan = false;
            state.cursor = 0u;
            state.scan = state.directory ? EScan::next : EScan::reconcile;
            break;
        }
        case EScan::next:
        {
            errno = 0;
            const dirent* const entry = state.api.next(state.directory);
            if (!entry)
            {
                if (errno) return errno;
                (void)state.api.close_directory(state.directory);
                state.directory = nullptr;
                state.cursor = 0u;
                state.scan = EScan::reconcile;
            }
            else if (event_number(entry->d_name, state.pending.event)) state.scan = EScan::inspect;
            break;
        }
        case EScan::reconcile:
        {
            return reconcile(source);
        }
        case EScan::finish:
        {
            const int error = check_live(source);
            if (error) return error;
            state.last_scan = now;
            state.ready = true;
            state.scan = state.rescan ? EScan::begin : EScan::idle;
            source.runtime->controller_backend(input::EControllerBackend::ready, state.diagnostic);
            break;
        }
        default:
        {
            if ((state.scan == EScan::admit) && (state.next_instance == UINT64_MAX))
            {
                return EOVERFLOW;
            }
            const int error = probe(source);
            if (error == EINTR) return error;
            if (error)
            {
                //  Only a denied open gets an access diagnostic. A file we
                //  already own failed a subsequent query or identity check.
                const bool verification_denied = (state.pending.fd >= 0) && ((error == EACCES) || (error == EPERM));
                diagnostic(state, (verification_denied ? ENODATA : error));
                if (state.pending.fd >= 0) (void)state.api.close(state.pending.fd);
                state.pending = {};
                state.scan = EScan::next;
            }
            break;
        }
    }
    return 0;
}

static void dispatch(SControllers& source, const std::uint64_t budget_ns) noexcept
{
    if (!source.evdev) return;
    SEvdev& state = *source.evdev;
    state.checked = false;
    if (!budget_ns) return;
    std::uint64_t start{};
    if ((source.clock.read(start).code != threading::EWaitError::none) || (start < state.last_scan))
    {
        fail(source, EIO);
        return;
    }
    constexpr std::uint64_t k_scan_interval_ns = 500000000u;
    source.work_pending = true;
    for (unsigned work = 0u; work < 64u; ++work)
    {
        std::uint64_t now{};
        if ((source.clock.read(now).code != threading::EWaitError::none) || (now < start))
        {
            fail(source, EIO);
            return;
        }
        if ((now - start) >= budget_ns) return;
        int error = state.checked ? advance(source, now) : check_live(source);
        if (!state.checked && !error) error = check_clock(source);
        if (error == EINTR) continue;
        if (error)
        {
            fail(source, error);
            return;
        }
        if (!state.checked && (state.scan == EScan::idle) &&
            (state.rescan || ((now - state.last_scan) >= k_scan_interval_ns)))
        {
            state.scan = EScan::begin;
        }
        state.checked = true;
        if (state.scan == EScan::idle)
        {
            source.work_pending = false;
            return;
        }
    }
}

static void eligibility(SControllers& source, const bool eligible) noexcept
{
    if (!source.evdev || (source.evdev->eligible == eligible))
    {
        return;
    }
    SEvdev& state = *source.evdev;
    state.eligible = eligible;
    for (SEvdevDevice& device : state.devices)
    {
        if (device.fd >= 0) invalidate_evdev(device.reports);
    }
}

static EControllerRead read_controller(SControllers& source, const std::uint64_t instance, const bool baseline,
    SControllerReading& reading) noexcept
{
    if (!source.evdev || !source.evdev->checked || !source.evdev->eligible || source.request.blocked)
    {
        return EControllerRead::empty;
    }
    SEvdev& state = *source.evdev;
    for (SEvdevDevice& device : state.devices)
    {
        if (device.info.device != instance) continue;
        SEvdevReports& reports = device.reports;
        const bool same_owner = (reports.request.connection == source.request.connection) &&
            (reports.request.generation == source.request.generation);
        if (!same_owner || (reports.request.loss != source.request.loss))
        {
            //  A stall notification advances the loss counter behind an
            //  existing barrier. Preserve only its duplicate suppression.
            const bool notified = same_owner && reports.stalled;
            invalidate_evdev(reports);
            reports.request = source.request;
            reports.stalled = notified;
        }
        const EControllerRead result = read_evdev(state.api, state.clock, device, baseline, reading, source);
        //  The shared read path publishes departure for this result.
        if (result == EControllerRead::disconnected) retire(state, device);
        return result;
    }
    return EControllerRead::disconnected;
}

const SControllerAdapter& controller_adapter() noexcept
{
    static const SControllerAdapter adapter{ &initialise, &dispatch, &read_controller, &destroy, &eligibility, true };
    return adapter;
}

}   //  namespace platform::native
#endif
