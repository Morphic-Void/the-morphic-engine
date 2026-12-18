
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    execution_availability.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    08 Dec 26
//
//  Native Executive input discovery without an extra native-window borrow.

#include "tests/input_host/execution.hpp"
#include <cstdio>

namespace input_host
{

static bool fixture_marker(const char* const name, const bool write = false) noexcept
{
    std::FILE* file{};
#if MV_PLATFORM_WINDOWS
    (void)fopen_s(&file, name, write ? "wb" : "rb");
#else
    file = std::fopen(name, write ? "wb" : "rb");
#endif
    if (!file) return false;
    static constexpr char marker[]{ "ready\n" };
    char bytes[sizeof(marker) - 1u]{};
    const bool complete = write ? (std::fwrite(marker, 1u, sizeof(bytes), file) == sizeof(bytes)) :
        ((std::fread(bytes, 1u, sizeof(bytes), file) == sizeof(bytes)) && (std::memcmp(bytes, marker, sizeof(bytes)) == 0));
    return (std::fclose(file) == 0) && complete;
}

bool CInputExecution::read_availability() noexcept
{
    if (!availability_view || borrows.record(1u).closing)
    {
        return false;
    }
    const threading::SNotificationReader notification = borrows.notification(1u);
    if (!notification.is_valid() || notification.failed())
    {
        fail();
        return false;
    }
    notification.clear_pending();
    platform::windows::SWindowAvailabilitySnapshot observed;
    const platform::windows::EWindowRead status = availability_view->state->read(observed);
    if (status == platform::windows::EWindowRead::retry)
    {
        poll();
        return false;
    }
    if ((status != platform::windows::EWindowRead::success) || (observed.provider != availability_view->provider.value) ||
        !observed.revision || (observed.revision < availability_snapshot.revision))
    {
        fail();
        return false;
    }
    availability_snapshot = observed;
    if (notification.pending()) runnable = true;
    return true;
}

void CInputExecution::availability_setup() noexcept
{
    using platform::windows::EWindowAvailability;
    if (setup == ESetup::availability_rendering)
    {
        if (!rendering_loaded)
        {
            if (operation.kind == EOperation::none)
            {
                if (!begin_module(modules::EModuleAction::ensure, module_ids::rendering)) fail();
            }
            else if (operation.done)
            {
                clear_operation();
                rendering_loaded = true;
                rendering_fixture.begin();
                arm_stage();
            }
        }
        else if (rendering_fixture.submitted())
        {
            if (availability_after && !fixture_marker("vulkan-device-close.ready"))
            {
                poll();
                return;
            }
            next_setup(availability_after ? ESetup::window_acquire : ESetup::availability_window);
        }
        return;
    }
    if (!read_availability()) return;
    if (!rendering_loaded)
    {
        if ((availability_snapshot.state != EWindowAvailability::no_window) || availability_snapshot.window)
        {
            fail();
            return;
        }
        MV_LOG(info, "Input availability no-window before Rendering provider {} revision {}",
            availability_snapshot.provider, availability_snapshot.revision);
        next_setup(ESetup::availability_rendering);
    }
    else if (availability_snapshot.state == EWindowAvailability::ready)
    {
        if (!availability_snapshot.window)
        {
            fail();
            return;
        }
        window.value = availability_snapshot.window;
        MV_LOG(info, "Input availability discovered provider {} window {} revision {} after {}",
            availability_snapshot.provider, window.value, availability_snapshot.revision, availability_after);
        next_setup(ESetup::catalogue_acquire);
    }
    else poll();
}

void CInputExecution::availability_exercise() noexcept
{
    using platform::windows::EWindowAvailability;
    if (!read_availability()) return;
    switch (exercise_step)
    {
        case 0u:
        {
            if (!pipes[0].view || !pipes[1].view || (pipes[0].view->provider.value != availability_snapshot.provider))
            {
                fail();
                break;
            }
            platform::input::SInputSnapshot desktop;
            if ((pipes[0].view->state->read(desktop) != platform::input::EStateRead::success) || desktop.ingress_pending)
            {
                poll();
                break;
            }
            MV_LOG(info, "Input availability desktop ingress pending {}", desktop.ingress_pending);
            MV_LOG(info, "Input availability desktop direct provider {} window {} connection {} controller {}",
                availability_snapshot.provider, window.value, pipes[0].view->connection.value, pipes[1].view->connection.value);
            if (!availability_graphics_first) close_reader(0u);
            ++exercise_step;
            runnable = true;
            break;
        }
        case 1u:
        {
            if (!availability_graphics_first && borrows.record(3u).live)
            {
                break;
            }
            if (!availability_graphics_first)
            {
                MV_LOG(info, "Input availability released desktop before graphics provider {} window {}",
                    availability_snapshot.provider, window.value);
            }
            if (availability_snapshot.state != EWindowAvailability::ready)
            {
                fail();
                break;
            }
            if (!fixture_marker("input-availability-close.ready", true))
            {
                fail();
                break;
            }
            MV_LOG(info, "Input availability ready for close provider {} window {} graphics first {}",
                availability_snapshot.provider, window.value, availability_graphics_first);
            ++exercise_step;
            arm_stage();
            break;
        }
        case 2u:
        {
            if (availability_graphics_first)
            {
                if (!fixture_marker("vulkan-device-close.retired"))
                {
                    poll();
                    break;
                }
                if ((availability_snapshot.state != EWindowAvailability::closing) || !borrows.record(3u).live)
                {
                    fail();
                    break;
                }
                close_reader(0u);
                MV_LOG(info, "Input availability released desktop after graphics provider {} window {}",
                    availability_snapshot.provider, window.value);
            }
            ++exercise_step;
            runnable = true;
            break;
        }
        case 3u:
        {
            if ((availability_snapshot.state != EWindowAvailability::no_window) || !rendering_fixture.complete())
            {
                poll();
                break;
            }
            if (availability_snapshot.window || !borrows.record(1u).live || !pipes[1].view)
            {
                fail();
                break;
            }
            // The independent controller can still have pending input/boundary
            // work after no-window publication. Service it within this stage's
            // existing deadline before asserting the final settled state.
            if (!active())
            {
                poll();
                break;
            }
            MV_LOG(info, "Input availability retained observer and controller after no-window provider {} revision {}",
                availability_snapshot.provider, availability_snapshot.revision);
            begin_cleanup();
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
