
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    execution_evdev.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    19 Dec 26
//
//  Linux Host controller acceptance through the catalogue and public readers.

#include "tests/input_host/execution.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace input_host
{
using namespace platform::input;

void CInputExecution::evdev_setup() noexcept
{
    if (!borrows.record(2u).terminal)
    {
        poll();
        return;
    }
    const services::SServiceView view = borrows.view(2u);
    if (!view.descriptor || (view.size != sizeof(SControllerCatalogueV1)) || (view.version != 1u))
    {
        fail();
        return;
    }
    evdev.catalogue = static_cast<const SControllerCatalogueV1*>(view.descriptor);
    const SControllerCatalogueV1& catalogue = *evdev.catalogue;
    if (!catalogue.state || (catalogue.consumer.value != instance.value) || (catalogue.provider.value != window_provider.value) ||
        (catalogue.size != sizeof(catalogue)) || (catalogue.version != 1u) ||
        (catalogue.pipe_capacity != k_controller_capacity) || (catalogue.device_capacity != k_device_capacity))
    {
        fail();
        return;
    }
    SCatalogueSnapshot& state = evdev.snapshot;
    if ((catalogue.state->read(state) != EStateRead::success) || (state.backend == EControllerBackend::initialising))
    {
        poll();
        return;
    }
    MV_LOG(info, "Input Host: evdev backend {} devices {} error {} overflow {} revision {}",
        static_cast<unsigned>(state.backend), state.count, state.error, state.overflow, state.revision);
    if ((!evdev.observe && (state.backend != EControllerBackend::ready)) ||
        (!ordinary && ((state.count != (evdev.delivery ? 4u : 0u)) || (bool(state.error) != evdev.denied) || state.overflow)))
    {
        fail();
        return;
    }
    index = 1u;
    next_setup(ESetup::pipe_acquire);
}

void CInputExecution::evdev_pass() noexcept
{
    if (!evdev.started)
    {
        for (unsigned slot = 1u; slot < k_pipe_count; ++slot)
        {
            const SPipe& pipe = pipes[slot];
            const SInputSnapshot& state = pipe.reader->snapshot();
            if (!evdev.observe && ((bool(state.device) != evdev.delivery) || pipe.applied || state.ingress_loss || state.action_loss))
            {
                fail();
                return;
            }
            evdev.devices[slot] = state.device;
            evdev.connections[slot] = pipe.view->connection.value;
            for (unsigned prior = 1u; prior < slot; ++prior)
            {
                if ((evdev.connections[prior] == evdev.connections[slot]) ||
                    (state.device && (evdev.devices[prior] == state.device)))
                {
                    fail();
                    return;
                }
            }
        }
        evdev.started = true;
        MV_LOG(info, "Input Host: evdev windowless catalogue and four controller pipes ready");
        if (!evdev.observe && !evdev.delivery)
        {
            begin_cleanup();
            return;
        }
        index = 0u;
        next_stage(EStage::setup);
        next_setup(ESetup::window_acquire);
        return;
    }
    if (evdev.delivery) evdev_delivery();
    else evdev_observe();
}

void CInputExecution::evdev_delivery() noexcept
{
    SPipe& desktop = pipes[0];
    if (!shared || shared->failed.load() || shared->feed_loss.load())
    {
        fail();
        return;
    }
    if (scenario_step >= 6u)
    {
        evdev_commands();
        return;
    }
    if (!desktop.view)
    {
        if (borrows.record(3u).live || desktop.pending)
        {
            poll();
            return;
        }
        if (borrows.record(1u).live)
        {
            x11.publication = nullptr;
            borrows.close_local(1u);
            poll();
            return;
        }
        desktop.reader.reset();
        desktop.last_sequence = 0u;
        desktop.retained = {};
        desktop.retained_trace = {};
        desktop.drained = desktop.boundary_acknowledged = false;
        std::memset(desktop.values, 0, sizeof(desktop.values));
        index = 0u;
        next_stage(EStage::setup);
        next_setup(ESetup::window_acquire);
        return;
    }
    if (operation.kind != EOperation::none)
    {
        if (!operation.done) return;
        clear_operation();
    }
    if (!active())
    {
        poll();
        return;
    }
    for (unsigned slot = 1u; slot < k_pipe_count; ++slot)
    {
        const SPipe& pipe = pipes[slot];
        const SInputSnapshot& state = pipe.reader->snapshot();
        if ((pipe.view->connection.value != evdev.connections[slot]) || state.ingress_loss || state.action_loss ||
            ((slot != 1u) && (state.device != evdev.devices[slot])))
        {
            fail();
            return;
        }
    }
    evdev_aggregate();
    SPipe& first = pipes[1];
    const SInputSnapshot& state = first.reader->snapshot();
    switch (scenario_step)
    {
        case 0u:
        {
            if ((evdev.previous_window == window.value) || (evdev.previous_desktop == desktop.view->connection.value) ||
                (state.device != evdev.devices[1]))
            {
                fail();
                return;
            }
            MV_LOG(info, "Input Host: evdev window {} desktop {} controller {} device {}", window.value,
                desktop.view->connection.value, first.view->connection.value, state.device);
            if (evdev.cycle && !command(ECommand::select_context, SSelectContext{ { evdev.previous_desktop }, 4u }, EStatus::stale))
            {
                fail();
            }
            next_scenario(1u);
            break;
        }
        case 1u:
        {
            SFeed frame;
            frame.value = (evdev.rounds & 1u) ? 0u : 1u;
            for (unsigned device = 0u; device < k_controller_capacity; ++device)
            {
                frame.device = device;
                if (!feed(frame)) fail();
            }
            frame.kind = EFeed::key;
            frame.device = 1u;
            if (!feed(frame)) fail();
            ++evdev.rounds;
            next_scenario(2u);
            break;
        }
        case 2u:
        {
            const float expected = (evdev.rounds & 1u) ? 1.0f : 0.0f;
            for (unsigned slot = 0u; slot < k_pipe_count; ++slot)
            {
                const SPipe& pipe = pipes[slot];
                const unsigned records = slot ? (evdev.rounds << 1u) : evdev.rounds;
                if (pipe.applied < records)
                {
                    poll();
                    return;
                }
                if ((pipe.applied != records) || (pipe.values[slot ? 100u : 7u][0] != expected) ||
                    (slot && (pipe.values[114][0] != expected)) || pipe.reader->snapshot().action_loss)
                {
                    fail();
                    return;
                }
            }
            if ((evdev.rounds == 1u) && (evdev.overlaps != 15u))
            {
                poll();
                return;
            }
            if (evdev.rounds == 32u)
            {
                evdev.previous_window = window.value;
                evdev.previous_desktop = desktop.view->connection.value;
                ++evdev.cycle;
                close_reader(0u);
                next_scenario(0u);
            }
            else if (evdev.rounds == 64u)
            {
                SFeed replacement;
                replacement.kind = EFeed::arrival;
                if (!feed(replacement)) fail();
                next_scenario(3u);
            }
            else next_scenario(1u);
            break;
        }
        case 3u:
        {
            SCatalogueSnapshot snapshot;
            if (state.device || (evdev.catalogue->state->read(snapshot) != EStateRead::success) || (snapshot.count != 4u))
            {
                poll();
                return;
            }
            if ((state.controller_state != EControllerState::disconnected) || !first.cancellations ||
                !command(ECommand::assign_device, SAssignDevice{ first.view->connection, evdev.devices[1], state.action_generation }, EStatus::stale))
            {
                fail();
            }
            next_scenario(4u);
            break;
        }
        case 4u:
        {
            if (state.device || !command(ECommand::assign_device,
                SAssignDevice{ first.view->connection, k_default_device, state.action_generation }))
            {
                fail();
            }
            next_scenario(5u);
            break;
        }
        case 5u:
        {
            if (!state.device || (state.device == evdev.devices[1]) || !evdev.overlap_records)
            {
                fail();
                return;
            }
            constexpr unsigned k_burst = 250u;
            if (!scenario_observation)
            {
                SFeed burst;
                burst.device = 3u;
                burst.repeats = k_burst;
                if (!feed(burst)) fail();
                scenario_observation = next_observation;
                return;
            }
            //  Wait for reader notifications without adding a polling
            //  deadline faster than ordinary Host housekeeping.
            if (pipes[4].applied < (128u + k_burst))
            {
                return;
            }
            if ((pipes[4].applied != (128u + k_burst)) || (pipes[4].values[114][0] != 0.0f))
            {
                fail();
                return;
            }
            MV_LOG(info, "Input Host: evdev 64 desktop actions and 128 actions per controller plus 250 more on pipe 4");
            MV_LOG(info, "Input Host: evdev stale window connection and device rejected");
            MV_LOG(info, "Input Host: evdev replacement {} explicitly assigned after {}", state.device, evdev.devices[1]);
            next_scenario(6u);
            break;
        }
        default:
        {
            fail();
            break;
        }
    }
}

//==============================================================================
//  Per-assignment evidence from validated public actions
//==============================================================================

static unsigned long long printable(const std::uint64_t value) noexcept
{
    return static_cast<unsigned long long>(value);
}

static std::uint64_t observation_time() noexcept
{
    std::uint64_t now{};
    if (platform::threading::query_awake_nanoseconds(now).code != platform::threading::EWaitError::none)
    {
        return 0u;
    }
    return now;
}

void CInputExecution::evdev_summary(const unsigned slot) noexcept
{
    const SPad& pad = evdev.pads[slot];
    if (!pad.device) return;
    std::printf("ENDPAD pipe=%u token=%llu usb=%04x:%04x records=%llu gen=%llu ctx=%u transitions=%u "
        "pipe_cancel=%llu pipe_loss=%llu/%llu pending=%u clock=%llu/%llu source_ns=%llu receipt_ns=%llu "
        "buttons=%04x down=%04x up=%04x diagonal=%x overlap=%x moving=%02x neutral=%02x both=%u "
        "low=%.3f,%.3f,%.3f,%.3f,%.3f,%.3f high=%.3f,%.3f,%.3f,%.3f,%.3f,%.3f\n",
        slot, printable(pad.device), pad.vendor, pad.product, printable(pad.records), printable(pad.generation), pad.context,
        pad.transitions, printable(pad.cancellations), printable(pad.ingress_loss), printable(pad.action_loss), unsigned(pad.pending),
        printable(pad.domain), printable(pad.epoch), printable(pad.time), printable(pad.receipt), pad.buttons, pad.pressed,
        pad.released, pad.diagonals, pad.overlap, pad.moving, pad.returned, pad.both_triggers,
        pad.low[0], pad.low[1], pad.low[2], pad.low[3], pad.low[4], pad.low[5],
        pad.high[0], pad.high[1], pad.high[2], pad.high[3], pad.high[4], pad.high[5]);
}

void CInputExecution::evdev_refresh(const unsigned slot) noexcept
{
    SPad& pad = evdev.pads[slot];
    const SPipe& pipe = pipes[slot];
    const SInputSnapshot& state = pipe.reader->snapshot();
    if (state.device != pad.device)
    {
        pad.cancellations = pipe.cancellations;
        evdev_summary(slot);
        pad = {};
        pad.device = state.device;
    }
    const bool pending = state.ingress_pending || state.pending;
    if ((pad.generation != state.action_generation) || (pad.cancellations != pipe.cancellations))
    {
        pad.buttons = pad.moving = pad.negative = pad.full = 0u;
        pad.stable_since = 0u;
        ++pad.transitions;
    }
    if ((pad.generation != state.action_generation) || (pad.pending != pending) ||
        (pad.cancellations != pipe.cancellations) || (pad.ingress_loss != state.ingress_loss) ||
        (pad.action_loss != state.action_loss))
    {
        std::printf("STATE pipe=%u token=%llu ctx=%u gen=%llu reason=%u pending=%u cancel=%llu loss=%llu/%llu state=%u awake_ns=%llu\n",
            slot, printable(state.device), state.context, printable(state.action_generation), state.action_reasons,
            unsigned(pending), printable(pipe.cancellations), printable(state.ingress_loss), printable(state.action_loss),
            static_cast<unsigned>(state.controller_state), printable(observation_time()));
    }
    pad.cancellations = pipe.cancellations;
    pad.ingress_loss = state.ingress_loss;
    pad.action_loss = state.action_loss;
    pad.generation = state.action_generation;
    if ((pad.domain != state.clock_domain) || (pad.epoch != state.clock_epoch)) pad.time = 0u;
    pad.domain = state.clock_domain;
    pad.epoch = state.clock_epoch;
    pad.receipt = state.receipt_awake_ns;
    pad.context = state.context;
    pad.pending = pending;
}

void CInputExecution::evdev_record(const unsigned slot, const SInputEvent& event) noexcept
{
    if (event.stream != k_actions) return;
    const unsigned subject = event.action.subject;
    const SPipe& pipe = pipes[slot];
    if (!slot)
    {
        ++evdev.desktop_records;
        if ((subject < 20u) || (subject > 27u) || !pipe.values[subject][0])
        {
            return;
        }
        if (subject == 27u)
        {
            if (evdev.delivery && (scenario_step != 15u))
            {
                fail();
                return;
            }
            evdev.exit = true;
        }
        else if (subject >= 23u) evdev.selected = subject - 22u;
        else if (!evdev.control)
        {
            evdev.control = subject;
            evdev.target = evdev.selected;
        }
        runnable = true;
        return;
    }
    evdev_refresh(slot);
    SPad& pad = evdev.pads[slot];
    if ((event.device != pad.device) || (event.generation != pad.generation) || (subject < 100u) || (subject > 117u) ||
        (event.clock_domain != pad.domain) || (event.clock_epoch != pad.epoch))
    {
        fail();
        return;
    }
    ++pad.records;
    pad.time = event.action.time_ns;
    const float* const value = pipe.values[subject];
    if (subject < 114u)
    {
        pad.stable_since = 0u;
        const unsigned bit = 1u << (subject - 100u);
        if (value[0])
        {
            pad.buttons |= bit;
            pad.pressed |= bit;
        }
        else
        {
            pad.buttons &= ~bit;
            pad.released |= bit;
        }
        if (++evdev.edges <= 8192u)
        {
            static constexpr const char* names[]{ "south", "east", "west", "north", "LB", "RB", "LS", "RS",
                "up", "down", "left", "right", "menu", "view" };
            std::printf("EDGE pipe=%u token=%llu gen=%llu seq=%llu clock=%llu/%llu ns=%llu button=%s active=%u awake_ns=%llu\n",
                slot, printable(pad.device), printable(pad.generation), printable(event.action.sequence), printable(pad.domain),
                printable(pad.epoch), printable(pad.time), names[subject - 100u], unsigned(value[0] != 0.0f),
                printable(observation_time()));
        }
        else ++evdev.omitted;
    }
    else
    {
        const bool stick = subject < 116u;
        const unsigned base = stick ? ((subject - 114u) << 1u) : (subject - 112u);
        for (unsigned i = 0u; i < (stick ? 2u : 1u); ++i)
        {
            const unsigned axis = base + i;
            const unsigned bit = 1u << axis;
            const bool active = value[i] != 0.0f;
            const bool negative = value[i] < 0.0f;
            const bool full = (value[i] >= 0.99f) || (value[i] <= -0.99f);
            if ((bool(pad.moving & bit) != active) || (bool(pad.negative & bit) != negative) ||
                (bool(pad.full & bit) != full))
            {
                pad.stable_since = 0u;
                if (++evdev.axes <= 4096u)
                {
                    static constexpr const char* names[]{ "LX", "LY", "RX", "RY", "LT", "RT" };
                    std::printf("AXIS pipe=%u token=%llu gen=%llu seq=%llu clock=%llu/%llu ns=%llu axis=%s value=%+.4f awake_ns=%llu\n",
                        slot, printable(pad.device), printable(pad.generation), printable(event.action.sequence),
                        printable(pad.domain), printable(pad.epoch), printable(pad.time), names[axis], value[i],
                        printable(observation_time()));
                }
                else ++evdev.omitted;
            }
            if (negative) pad.negative |= bit;
            else pad.negative &= ~bit;
            if (full) pad.full |= bit;
            else pad.full &= ~bit;
            pad.low[axis] = std::min(pad.low[axis], value[i]);
            pad.high[axis] = std::max(pad.high[axis], value[i]);
            if (value[i]) pad.moving |= bit;
            else if (pad.moving & bit)
            {
                pad.moving &= ~bit;
                pad.returned |= bit;
            }
        }
    }
}

//  Sample whole drained reader states. A public action stream has no
//  cross-pipe order and cannot prove simultaneous physical actuation.
void CInputExecution::evdev_aggregate() noexcept
{
    const std::uint64_t now = observation_time();
    unsigned active = 0u;
    for (unsigned slot = 1u; slot < k_pipe_count; ++slot)
    {
        const SPipe& pipe = pipes[slot];
        SPad& pad = evdev.pads[slot];
        SInputSnapshot current;
        if (!pipe.view || !pipe.drained || pipe.pending || pipe.boundary_prepared || !pad.device ||
            (pipe.view->state->read(current) != EStateRead::success) || (current.phase != EPhase::active) ||
            current.pending || current.ingress_pending || (current.device != pad.device) ||
            (current.action_generation != pad.generation) || (current.committed != pipe.last_sequence))
        {
            pad.stable_since = 0u;
            continue;
        }
        //  Require repeated stable observations. A service call may have
        //  drained the first actions while the mapper is still publishing.
        if (!pad.stable_since) pad.stable_since = now;
        if (!now || (now < pad.stable_since) || ((now - pad.stable_since) < 10000000u))
        {
            continue;
        }
        const unsigned hat = (pad.buttons >> 8u) & 15u;
        if (hat == 5u) pad.diagonals |= 1u;
        if (hat == 9u) pad.diagonals |= 2u;
        if (hat == 6u) pad.diagonals |= 4u;
        if (hat == 10u) pad.diagonals |= 8u;
        if ((pad.moving & 48u) == 48u) pad.both_triggers |= 1u;
        if ((pad.full & 48u) == 48u) pad.both_triggers |= 2u;
        if (pad.buttons || pad.moving) active |= 1u << (slot - 1u);
    }
    for (unsigned slot = 1u; slot < k_pipe_count; ++slot)
    {
        const unsigned own = 1u << (slot - 1u);
        if (!(active & own)) continue;
        SPad& pad = evdev.pads[slot];
        for (unsigned other = slot + 1u; other < k_pipe_count; ++other)
        {
            const unsigned bit = 1u << (other - 1u);
            if (!(active & bit)) continue;
            SPad& peer = evdev.pads[other];
            if (!(pad.overlap & bit) || !(peer.overlap & own))
            {
                std::printf("OVERLAP observed_pipes=%u,%u tokens=%llu,%llu buttons=%04x,%04x axes=%02x,%02x awake_ns=%llu\n",
                    slot, other, printable(pad.device), printable(peer.device), pad.buttons, peer.buttons,
                    pad.moving, peer.moving, printable(now));
            }
            pad.overlap |= bit;
            peer.overlap |= own;
            evdev.overlaps |= bit | own;
            ++evdev.overlap_records;
        }
    }
}

void CInputExecution::evdev_status(const bool closing) noexcept
{
    for (unsigned slot = 1u; slot < k_pipe_count; ++slot)
    {
        if (!pipes[slot].view) continue;
        evdev_refresh(slot);
        const SPad& pad = evdev.pads[slot];
        const auto& values = pipes[slot].values;
        std::printf("PAD %c%u token=%llu usb=%04x:%04x ctx=%u pending=%u mask=%04x "
            "L=%+.2f,%+.2f R=%+.2f,%+.2f T=%.2f,%.2f records=%llu cancel=%llu loss=%llu/%llu clock=%llu/%llu\n",
            ((slot == evdev.selected) ? '*' : ' '), slot, printable(pad.device), pad.vendor, pad.product, pad.context,
            unsigned(pad.pending), pad.buttons, values[114][0], values[114][1], values[115][0], values[115][1],
            values[116][0], values[117][0], printable(pad.records), printable(pad.cancellations), printable(pad.ingress_loss),
            printable(pad.action_loss), printable(pad.domain), printable(pad.epoch));
        if (closing) evdev_summary(slot);
    }
    std::printf("SESSION %s backend=%u devices=%u error=%u selected=%u focus=%u changes=%llu desktop=%llu "
        "observed_overlap=%x pair_samples=%llu edges=%llu axes=%llu omitted=%llu exit=%s\n",
        (closing ? "close" : "live"), static_cast<unsigned>(evdev.snapshot.backend),
        evdev.snapshot.count, evdev.snapshot.error, evdev.selected, evdev.focus, printable(evdev.focus_changes),
        printable(evdev.desktop_records), evdev.overlaps, printable(evdev.overlap_records),
        printable(evdev.edges), printable(evdev.axes), printable(evdev.omitted),
        (closing ? (evdev.exit ? "escape" : "timeout") : "none"));
    std::fflush(stdout);
}

void CInputExecution::evdev_observe() noexcept
{
    using platform::threading::EWaitError;
    if (!evdev.announced)
    {
        const std::uint64_t duration = option("MORPHIC_INPUT_DURATION", "120") ? 120000u : 60000u;
        if (native_deadline.set_after_milliseconds(duration).code != EWaitError::none)
        {
            fail();
            return;
        }
        evdev.announced = true;
        arm_stage(duration + 10000u);
        if (evdev.observe) std::printf("WINDOW %u\n", static_cast<unsigned>(native_window));
        std::printf("SESSION keys=1-4:pipe C:context R:assign U:unassign Esc:finish duration_ms=%llu\n", printable(duration));
    }
    std::uint64_t remaining{}, now{};
    if ((native_deadline.remaining_nanoseconds(remaining).code != EWaitError::none) ||
        (platform::threading::query_awake_nanoseconds(now).code != EWaitError::none))
    {
        fail();
        return;
    }
    next_wake = std::min(next_wake, UINT64_C(16666667));
    platform::windows::SWindowSnapshot window_state;
    if (x11.publication->read(window_state) == platform::windows::EWindowRead::success)
    {
        const unsigned focus = static_cast<unsigned>(window_state.focus);
        if (focus != evdev.focus)
        {
            ++evdev.focus_changes;
            evdev.focus = focus;
            std::printf("FOCUS value=%u awake_ns=%llu\n", focus, printable(now));
        }
    }
    (void)evdev.catalogue->state->read(evdev.snapshot);
    evdev_aggregate();
    if (now >= evdev.display)
    {
        evdev_status(false);
        evdev.display = now + 200000000u;
    }

    if (operation.kind != EOperation::none)
    {
        if (!operation.done) return;
        if (operation.request.opcode == static_cast<std::uint16_t>(ECommand::device_metadata))
        {
            if (operation.result.status == EStatus::success)
            {
                SDeviceMetadataResult result;
                if (operation.result.payload_size != sizeof(result))
                {
                    fail();
                    return;
                }
                std::memcpy(&result, operation.result.payload, sizeof(result));
                for (SPad& pad : evdev.pads)
                {
                    if (pad.device != result.device)
                    {
                        continue;
                    }
                    pad.identified = true;
                    pad.vendor = result.vendor;
                    pad.product = result.product;
                    std::printf("DEVICE token=%llu usb=%04x:%04x\n", printable(pad.device), pad.vendor, pad.product);
                }
            }
        }
        else
        {
            std::printf("COMMAND pipe=%u operation=%u status=%u\n",
                evdev.target, evdev.control, static_cast<unsigned>(operation.result.status));
            if ((evdev.control == 20u) && (operation.result.status != EStatus::success))
            {
                //  Retry a refused context request while locally inhibited.
                evdev.resume = 0u;
            }
            else evdev.control = 0u;
        }
        clear_operation();
    }
    if (evdev.exit || !remaining)
    {
        if (evdev.delivery)
        {
            const SInputSnapshot& stalled = pipes[1].reader->snapshot();
            if (!remaining || !evdev.exit || (scenario_step != 15u) || !stalled.ingress_pending || !stalled.ingress_loss)
            {
                fail();
                return;
            }
            MV_LOG(info, "Input Host: evdev controls, metadata, context and assignment passed, Escape observed with pending recovery");
        }
        evdev_status(true);
        begin_cleanup();
        return;
    }
    if (evdev.resume)
    {
        SPipe& pipe = pipes[evdev.resume];
        if (!pipe.pending && !pipe.boundary_prepared && (pipe.reader->snapshot().transition == evdev.transition) &&
            pipe.reader->resume_application(pipe.boundary, k_actions))
        {
            evdev.resume = 0u;
        }
    }
    if (evdev.control && !evdev.resume)
    {
        SPipe& pipe = pipes[evdev.target];
        const SInputSnapshot& state = pipe.reader->snapshot();
        if (pipe.pending || pipe.boundary_prepared || state.pending)
        {
            return;
        }
        if (evdev.control == 20u)
        {
            if (!pipe.reader->cancel_application(k_actions))
            {
                return;
            }
            evdev.resume = evdev.target;
            if (!command(ECommand::select_context, SSelectContext{ pipe.view->connection, ((state.context == 4u) ? 5u : 4u) }))
            {
                fail();
            }
            evdev.transition = operation.request.request.value;
        }
        else
        {
            const std::uint64_t device = (evdev.control == 21u) ? k_default_device : k_unassigned_device;
            if (!command(ECommand::assign_device, SAssignDevice{ pipe.view->connection, device, state.action_generation }))
            {
                fail();
            }
        }
        return;
    }
    for (unsigned slot = 1u; slot < k_pipe_count; ++slot)
    {
        const SPad& pad = evdev.pads[slot];
        if (pad.device && !pad.identified)
        {
            if (!command(ECommand::device_metadata, SDeviceMetadata{ borrows.record(2u).token, pad.device }))
            {
                fail();
            }
            break;
        }
    }
}

//  Exercise observation controls with the existing test feed and a
//  controlled window. No external desktop or device input is involved.
void CInputExecution::evdev_commands() noexcept
{
    evdev_observe();
    if (failed || cleaning || (operation.kind != EOperation::none) || evdev.control || evdev.resume)
    {
        return;
    }
    const auto tap = [&](const unsigned code)
    {
        SFeed key;
        key.kind = EFeed::key;
        key.device = code;
        key.value = 1u;
        if (!feed(key)) fail();
        key.value = 0u;
        if (!feed(key)) fail();
        next_scenario(scenario_step + 1u);
    };
    const auto motion = [&](const unsigned value)
    {
        SFeed frame;
        frame.device = 1u;
        frame.value = value;
        if (!feed(frame)) fail();
        next_scenario(scenario_step + 1u);
    };
    const SPad& pad = evdev.pads[2];
    switch (scenario_step)
    {
        case 6u:
        {
            if (!pad.identified) return;
            motion(2u);
            break;
        }
        case 7u:
        {
            //  Radially limited sticks have two components near 0.707
            //  at the corner. Only the two triggers should reach 1.0.
            if (!(pad.diagonals & 1u) || (pad.moving != 63u) || (pad.full != 48u))
            {
                return;
            }
            motion(3u);
            break;
        }
        case 8u:
        {
            if (!(pad.diagonals & 8u)) return;
            motion(4u);
            break;
        }
        case 9u:
        {
            if (pad.buttons || pad.moving)
            {
                return;
            }
            if ((pad.pressed != 0x3fffu) || (pad.released != 0x3fffu) || (pad.returned != 63u) ||
                (pad.both_triggers != 3u) || (pad.diagonals != 9u))
            {
                fail();
                return;
            }
            tap(28u); //  Select pipe two.
            break;
        }
        case 10u:
        {
            if (evdev.selected == 2u) tap(3u); //  C
            break;
        }
        case 11u:
        {
            if ((pad.context == 5u) && !pad.pending) tap(21u); //  U
            break;
        }
        case 12u:
        {
            if (!pad.device && !pad.pending) tap(18u); //  R
            break;
        }
        case 13u:
        {
            if (!pad.identified || pad.pending || (pad.device != evdev.devices[2]))
            {
                return;
            }
            SFeed drop;
            drop.kind = EFeed::history_loss;
            if (!feed(drop)) fail();
            next_scenario(14u);
            break;
        }
        case 14u:
        {
            const SInputSnapshot& stalled = pipes[1].reader->snapshot();
            if (!stalled.ingress_pending || !stalled.ingress_loss || stalled.pending || pipes[1].pending)
            {
                return;
            }
            tap(38u); //  Escape
            break;
        }
        case 15u:
        {
            break;
        }
        default:
        {
            fail();
            break;
        }
    }
}

}   //  namespace input_host
