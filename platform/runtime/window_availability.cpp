
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    window_availability.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    08 Dec 26
//
//  Publishes single-window availability through independent Host-routed borrows.

#include <cstring>
#include "runtime/platform_runtime.hpp"

namespace platform::runtime
{

using services::EServiceStatus;
using windows::EWindowAvailability;
using windows::EWindowCommand;

void CPlatformRuntime::availability_changed() noexcept
{
    if (m_availability_terminal) return;
    EWindowAvailability state = EWindowAvailability::no_window;
    if (m_failed || m_availability_failure) state = EWindowAvailability::unavailable;
    else if (m_window.token.value)
    {
        state = (m_window.snapshot.phase == windows::EWindowPhase::closing) ? EWindowAvailability::closing :
            (m_creator_ready ? EWindowAvailability::ready : EWindowAvailability::preparing);
    }
    else if (m_stopping) state = EWindowAvailability::unavailable;
    const std::uint32_t failure = m_failed ? UINT32_MAX : m_availability_failure;
    if (m_availability.revision && (m_availability.state == state) &&
        (m_availability.window == m_window.token.value) && (m_availability.failure == failure))
    {
        return;
    }
    m_availability.provider = m_context.instance.value;
    m_availability.window = m_window.token.value;
    m_availability.state = state;
    m_availability.failure = failure;
    if (m_availability.revision < UINT64_MAX) ++m_availability.revision;
    if (m_availability.revision == UINT64_MAX)
    {
        m_availability.state = EWindowAvailability::unavailable;
        m_availability.failure = UINT32_MAX;
        m_availability_terminal = true;
    }
    if (!m_availability_publication.publish(m_availability)) m_availability_terminal = true;
    for (TInstance<SWindowAvailabilityUse>& owned : m_availability_uses)
    {
        if (owned && owned->ready && !owned->closing && !owned->notification.signal())
        {
            owned->closing = true;
            complete(owned->completion, EServiceStatus::delivery_failed);
        }
    }
    if (m_availability_terminal) native_failure(UINT32_MAX);
}

bool CPlatformRuntime::availability_command(const services::SDispatchedCommand& dispatched) noexcept
{
    const services::ServiceRequest& command = dispatched.command;
    const bool acquire = command.opcode == static_cast<std::uint16_t>(EWindowCommand::acquire_availability);
    EServiceStatus status = EServiceStatus::success;
    TInstance<SWindowAvailabilityUse>* free = nullptr;
    if (m_stopping) status = EServiceStatus::closing;
    else if (acquire)
    {
        if (command.payload_size) status = EServiceStatus::invalid_request;
        else
        {
            for (TInstance<SWindowAvailabilityUse>& owned : m_availability_uses)
            {
                if (!owned)
                {
                    free = &owned;
                    break;
                }
            }
            if (!free) status = EServiceStatus::busy;
        }
    }
    else if (command.payload_size != sizeof(windows::SWindowAvailabilityReady)) status = EServiceStatus::invalid_request;
    std::int32_t completion = reserve(command, (acquire && (status == EServiceStatus::success)));
    if (completion < 0)
    {
        if (!acquire || (status != EServiceStatus::success))
        {
            return false;
        }
        status = EServiceStatus::busy;
        completion = reserve(command, false);
        if (completion < 0) return false;
    }
    if (status != EServiceStatus::success)
    {
        complete(completion, status);
        return true;
    }
    if (acquire)
    {
        if (!free->emplace(m_clock))
        {
            complete(completion, EServiceStatus::allocation_failed);
            return true;
        }
        SWindowAvailabilityUse& use = **free;
        use.acquisition = dispatched;
        use.completion = completion;
        use.view.provider = m_context.instance;
        use.view.consumer = dispatched.requester;
        use.view.state = &m_availability_publication;
        const modules::EBudgetStatus budget = use.budget.start(m_context.execution->restriction, UINT64_C(5000000000));
        if ((budget != modules::EBudgetStatus::running) && (budget != modules::EBudgetStatus::restricted))
        {
            use.closing = true;
            complete(completion, EServiceStatus::native_failure);
        }
        return true;
    }
    windows::SWindowAvailabilityReady request;
    std::memcpy(&request, command.payload, sizeof(request));
    SWindowAvailabilityUse* use = nullptr;
    for (TInstance<SWindowAvailabilityUse>& owned : m_availability_uses)
    {
        if (owned && request.borrow.value && (owned->borrow.value == request.borrow.value)) use = &*owned;
    }
    if (!use) status = EServiceStatus::stale;
    else if ((use->acquisition.client.value != dispatched.client.value) ||
        (use->acquisition.requester.value != dispatched.requester.value) ||
        (use->acquisition.command.route.value != command.route.value)) status = EServiceStatus::invalid_request;
    else if (request.acquisition.value != use->acquisition.command.request.value) status = EServiceStatus::stale;
    else if (use->closing) status = EServiceStatus::closing;
    else if (use->ready)
    {
        status = (request.registration.value == use->registration.value) ? EServiceStatus::success : EServiceStatus::stale;
    }
    else
    {
        const modules::EBudgetStatus budget = use->budget.observe().status;
        if (budget == modules::EBudgetStatus::retry) status = EServiceStatus::busy;
        else if ((budget == modules::EBudgetStatus::expired) || (budget == modules::EBudgetStatus::failed))
        {
            status = (budget == modules::EBudgetStatus::expired) ? EServiceStatus::timed_out : EServiceStatus::native_failure;
            use->closing = true;
            complete(use->completion, status);
        }
        else
        {
            status = m_services.bind_borrow_notification(use->borrow, request.registration, &use->notification);
            if (status == EServiceStatus::success)
            {
                use->registration = request.registration;
                use->ready = true;
                //  Publish-before-signal also covers no window and creation before
                //  registration. No event history or native-window use is retained.
                if (!use->notification.signal())
                {
                    use->closing = true;
                    status = EServiceStatus::delivery_failed;
                }
                complete(use->completion, status);
            }
        }
    }
    if (status == EServiceStatus::busy)
    {
        m_completions[completion] = {};
        return false;
    }
    complete(completion, status);
    return true;
}

void CPlatformRuntime::availability_message(const ::threading::CErasedPodMsg& message) noexcept
{
    services::ServiceBorrowControl control;
    services::ServiceRequestCancelled cancelled;
    const bool borrow_control = message.copy_payload_to(control);
    const bool cancellation = !borrow_control && message.copy_payload_to(cancelled);
    for (TInstance<SWindowAvailabilityUse>& owned : m_availability_uses)
    {
        if (!owned) continue;
        SWindowAvailabilityUse& use = *owned;
        if (borrow_control && control.borrow.value && (control.borrow.value == use.borrow.value) &&
            (control.route.value == use.acquisition.command.route.value) &&
            (control.request.value == use.acquisition.command.request.value))
        {
            use.closing = true;
            if (control.control == services::EServiceBorrowControl::consumer_quiescent) use.quiescence = control.quiescence;
        }
        else if (cancellation && (cancelled.route.value == use.acquisition.command.route.value) &&
            (cancelled.request.value == use.acquisition.command.request.value))
        {
            use.closing = true;
            complete(use.completion, EServiceStatus::cancelled);
        }
    }
}

void CPlatformRuntime::progress_availability() noexcept
{
    for (TInstance<SWindowAvailabilityUse>& owned : m_availability_uses)
    {
        if (!owned) continue;
        SWindowAvailabilityUse& use = *owned;
        if (m_stopping) use.closing = true;
        if (!use.ready && !use.closing)
        {
            const modules::EBudgetStatus budget = use.budget.observe().status;
            if ((budget == modules::EBudgetStatus::expired) || (budget == modules::EBudgetStatus::failed))
            {
                use.closing = true;
                complete(use.completion, ((budget == modules::EBudgetStatus::expired) ? EServiceStatus::timed_out : EServiceStatus::native_failure));
            }
            else if (!use.borrow.value && (budget != modules::EBudgetStatus::retry))
            {
                const services::SServiceBorrowOffer offer{ use.acquisition.command.route, use.acquisition.command.request,
                    { &use.view, sizeof(use.view), 1u } };
                const EServiceStatus status = m_services.prepare_borrow(&offer, &use.borrow);
                if ((status != EServiceStatus::success) && (status != EServiceStatus::busy))
                {
                    use.closing = true;
                    complete(use.completion, status);
                }
            }
        }
        const services::SServiceBorrowOffer pending{ use.acquisition.command.route, use.acquisition.command.request,
            { &use.view, sizeof(use.view), 1u } };
        if (!use.borrow.value && m_services.preparing(pending))
        {
            if (m_services.prepare_borrow(&pending, &use.borrow) == EServiceStatus::busy)
            {
                continue;
            }
        }
        if (!use.closing) continue;
        complete(use.completion, EServiceStatus::closing);
        use.notification = {};
        if (!use.retirement_started && use.borrow.value)
        {
            const EServiceStatus status = m_services.begin_borrow_retirement(use.borrow);
            if (status == EServiceStatus::success) use.retirement_started = true;
            else if (status != EServiceStatus::busy) native_failure(static_cast<std::uint32_t>(status));
        }
        //  Execution-ended is sufficient for this immutable CPU publication.
        //  It is deliberately not used to discharge a native-window dependency.
        const bool quiescent = !use.borrow.value || (use.quiescence == services::EServiceQuiescence::never_published) ||
            (use.quiescence == services::EServiceQuiescence::relinquished) || (use.quiescence == services::EServiceQuiescence::execution_ended);
        if (quiescent && m_services.retire_bindings(use.borrow) && (use.completion < 0))
        {
            if (!use.borrow.value || (m_services.finish_borrow_retirement(use.borrow) == EServiceStatus::success))
            {
                owned.reset();
            }
        }
    }
}

}   //  namespace platform::runtime
