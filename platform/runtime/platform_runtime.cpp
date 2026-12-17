
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    platform_runtime.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    04 Nov 26
//
//  Implements Platform command handling, borrowed window lifetimes and retained
//  replies, coordinating native calls with Host restrictions and shutdown.

#include <cstring>
#include "runtime/platform_runtime.hpp"
#include "runtime/input_acceptance.hpp"
#include "framework/threading/messages/CErasedPodMsg.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include "framework/module/module_messages.hpp"
#include "debug/macros.hpp"

namespace platform::runtime
{

bool CPlatformRuntime::failed() const noexcept
{
    return m_failed;
}

std::uint64_t CPlatformRuntime::desktop_epoch() noexcept
{
    m_desktop.synchronise();
    return m_desktop.epoch();
}

bool CPlatformRuntime::desktop_needs_baseline() const noexcept
{
    return m_desktop.needs_baseline();
}

std::uint64_t CPlatformRuntime::desktop_text_epoch() const noexcept
{
    return m_desktop.text_epoch();
}

bool CPlatformRuntime::desktop_text_pending() const noexcept
{
    return m_desktop.text_pending();
}

void CPlatformRuntime::native_stop() noexcept
{
    m_host_stop = true;
}

using services::EServiceStatus;
using windows::EWindowCommand;
using windows::EWindowPhase;

template<typename T>
static bool payload(const services::ServiceRequest& command, T& value) noexcept
{
    if (command.payload_size != sizeof(T)) return false;
    std::memcpy(&value, command.payload, sizeof(T));
    return true;
}

CPlatformRuntime::CPlatformRuntime(const modules::SExecutionContext& context,
    const native::SWindowAdapter& adapter, const platform::threading::SAwakeClock clock,
    const native::SControllerAdapter& controllers, const native::SReportAdapter& reports) noexcept
    : m_context{ context }, m_communication{ *context.communication }, m_services{ m_communication },
      m_adapter{ adapter }, m_clock{ clock }, m_report_config{ reports, clock },
      m_controller_adapter{ controllers }, m_preparation{ clock }
{
    m_window.native.runtime = this;
    m_controllers.runtime = this;
    m_controllers.clock = clock;
}

bool CPlatformRuntime::initialise() noexcept
{
    catalogue_changed();
    availability_changed();
    return m_context.communication && m_context.execution && m_context.execution->restriction.is_valid() &&
        m_adapter.create && m_adapter.dispatch && m_adapter.destroy && m_uses.initialise() && m_input_installations.initialise();
}

std::int32_t CPlatformRuntime::reserve(const services::ServiceRequest& command, const bool acquisition) noexcept
{
    const std::int32_t first = acquisition ? 0 : 32, end = acquisition ? 32 : 96;
    for (auto index = first; index < end; ++index)
    {
        auto& completion = m_completions[index];
        if (completion.live) continue;
        completion = {};
        completion.live = true;
        completion.reply.route = command.route;
        completion.reply.request = command.request;
        completion.reply.opcode = command.opcode;
        return index;
    }
    return -1;
}

void CPlatformRuntime::complete(const std::int32_t slot, const EServiceStatus status) noexcept
{
    if ((slot < 0) || !m_completions[slot].live || m_completions[slot].terminal)
    {
        return;
    }
    m_completions[slot].reply.status = status;
    m_completions[slot].terminal = true;
}

void CPlatformRuntime::flush_completions() noexcept
{
    for (std::int32_t index = 0; index < 96; ++index)
    {
        auto& completion = m_completions[index];
        if (!completion.live || !completion.terminal)
        {
            continue;
        }
        const EServiceStatus status = m_services.complete(&completion.reply);
        if (status == EServiceStatus::busy) continue;
        if (status != EServiceStatus::success)
        {
            native_failure(static_cast<std::uint32_t>(status));
            continue;
        }
        for (auto slot = m_uses.first_live(); slot >= 0; slot = m_uses.next_live(slot))
        {
            auto& use = *m_uses.get_object(slot);
            if (use.completion == index)
            {
                use.completion = -1;
            }
        }
        for (TInstance<CInputConnection>& connection : m_inputs)
        {
            if (connection && (connection->completion == index))
            {
                connection->completion = -1;
            }
        }
        if (m_preparation.completion == index) m_preparation.completion = -1;
        for (TInstance<SCatalogueUse>& use : m_catalogues)
        {
            if (use && (use->completion == index)) use->completion = -1;
        }
        for (TInstance<SWindowAvailabilityUse>& use : m_availability_uses)
        {
            if (use && (use->completion == index)) use->completion = -1;
        }
        completion = {};
    }
}

SWindowUse* CPlatformRuntime::find(const services::SServiceBorrow borrow) noexcept
{
    if (!borrow.value) return nullptr;
    for (auto slot = m_uses.first_live(); slot >= 0; slot = m_uses.next_live(slot))
    {
        auto* const use = m_uses.get_object(slot);
        if (use->borrow.value == borrow.value) return use;
    }
    return nullptr;
}

bool CPlatformRuntime::owns(const SWindowUse& use, const services::SDispatchedCommand& command) const noexcept
{
    return (use.acquisition.client.value == command.client.value) &&
        (use.acquisition.requester.value == command.requester.value) &&
        (use.acquisition.command.route.value == command.command.route.value);
}

bool CPlatformRuntime::holder(const services::SDispatchedCommand& command, const bool controller) const noexcept
{
    for (auto slot = m_uses.first_live(); slot >= 0; slot = m_uses.next_live(slot))
    {
        const auto& use = *m_uses.get_object(slot);
        if (!use.closing && owns(use, command) && (!controller || use.view.controller))
        {
            return true;
        }
    }
    return false;
}

void CPlatformRuntime::acquire(const services::SDispatchedCommand& command, const bool create, const std::int32_t completion,
    const windows::EWindowMode mode, const std::uint32_t interests) noexcept
{
    const auto slot = m_uses.emplace(m_clock);
    if (slot < 0)
    {
        complete(completion, EServiceStatus::allocation_failed);
        return;
    }
    ++m_use_count;
    auto& use = *m_uses.get_object(slot);
    use.interests = interests;
    use.acquisition = command;
    use.completion = completion;
    const auto budget = use.budget.start(m_context.execution->restriction, 5000000000u);
    if ((budget != modules::EBudgetStatus::running) && (budget != modules::EBudgetStatus::restricted))
    {
        close_use(use, EServiceStatus::native_failure);
        return;
    }
    if (create)
    {
        m_window.token.value = m_next_window;
        m_next_window = (m_next_window == UINT64_MAX) ? 0u : (m_next_window + 1u);
        m_window.snapshot = {};
        m_window.native.creation = { mode, windows::EWindowMode::windowed,
            static_cast<std::uint32_t>(mode != windows::EWindowMode::windowed) };
        m_window.native.kind = windows::ENativeWindow::windows;
        m_window.native.x11 = {};
        m_window.destruction_failed = false;
        m_creator_ready = false;
        m_availability_failure = 0u;
        availability_changed();
        const auto scope = enter_native(0u);
        if (!scope.value)
        {
            close_use(use, EServiceStatus::native_failure);
            return;
        }
        m_window.native.wait_source = {};
        const auto status = m_adapter.create(m_window.native);
        if (m_window.native.wait_source.kind != threading::EOwnerWaitSourceKind::none)
        {
            m_window.native.wait_source.generation = ++m_source_generation;
        }
        leave_native(scope);
        if (status != EServiceStatus::success)
        {
            m_availability_failure = static_cast<std::uint32_t>(status);
            close_window();
            close_use(use, status);
            return;
        }
    }
    use.view.provider = m_context.instance;
    use.view.window = m_window.token;
    use.view.controller = create ? 1u : 0u;
    use.view.kind = m_window.native.kind;
    use.view.creation = m_window.native.creation;
    use.view.x11 = m_window.native.x11;
    if (use.view.kind == windows::ENativeWindow::windows)
    {
        use.view.native_window = m_window.native.handle;
        use.view.native_instance = m_window.native.instance;
    }
    use.view.state = &m_window.publication;
    if (!use.view.is_valid())
    {
        close_use(use, EServiceStatus::native_failure);
        return;
    }
    publish();
}

EServiceStatus CPlatformRuntime::ready(const services::SDispatchedCommand& command, const windows::SWindowReady& request) noexcept
{
    auto* const use = find(request.borrow);
    if (!use || (request.window.value != m_window.token.value))
    {
        return EServiceStatus::stale;
    }
    if (!owns(*use, command))
    {
        return EServiceStatus::invalid_request;
    }
    if (use->closing || (m_window.snapshot.phase == EWindowPhase::closing))
    {
        return EServiceStatus::closing;
    }
    if (use->ready)
    {
        return (use->registration.value == request.registration.value) ? EServiceStatus::success : EServiceStatus::stale;
    }
    const auto budget = use->budget.observe().status;
    if (budget == modules::EBudgetStatus::retry)
    {
        return EServiceStatus::busy;
    }
    if ((budget == modules::EBudgetStatus::expired) || (budget == modules::EBudgetStatus::failed))
    {
        close_use(*use, ((budget == modules::EBudgetStatus::expired) ? EServiceStatus::timed_out : EServiceStatus::native_failure));
        return EServiceStatus::closing;
    }
    const EServiceStatus status = m_services.bind_borrow_notification(use->borrow, request.registration, &use->notification);
    if (status != EServiceStatus::success) return status;
    use->registration = request.registration;
    if (!use->notification.signal())
    {
        native_failure(static_cast<std::uint32_t>(EServiceStatus::delivery_failed));
        return EServiceStatus::delivery_failed;
    }
    use->ready = true;
    if (use->view.controller)
    {
        m_creator_ready = true;
        availability_changed();
    }
    complete(use->completion, EServiceStatus::success);
    return EServiceStatus::success;
}

bool CPlatformRuntime::command(const services::SDispatchedCommand& dispatched) noexcept
{
#if defined(MV_INPUT_ACCEPTANCE)
    if (dispatched.contract.number == acceptance::k_contract.number)
    {
        return acceptance::command(*this, dispatched);
    }
#endif
    if (dispatched.contract.number == input::k_input_contract.number)
    {
        return input_command(dispatched);
    }
    const auto& command = dispatched.command;
    const auto opcode = static_cast<EWindowCommand>(command.opcode);
    EServiceStatus rejection = EServiceStatus::success;
    if (command.flags || command.reserved || (command.payload_size > sizeof(command.payload)) ||
        (dispatched.contract.number != windows::k_window_contract.number) ||
        (dispatched.contract.version != windows::k_window_contract.version))
    {
        rejection = EServiceStatus::invalid_request;
    }
    for (auto index = command.payload_size; index < sizeof(command.payload); ++index)
    {
        if (command.payload[index])
        {
            rejection = EServiceStatus::invalid_request;
        }
    }
    if ((rejection == EServiceStatus::success) &&
        ((opcode == EWindowCommand::acquire_availability) || (opcode == EWindowCommand::availability_ready)))
    {
        return availability_command(dispatched);
    }
    const bool create = opcode == EWindowCommand::create_window;
    const bool acquisition = create || (opcode == EWindowCommand::acquire_window);
    windows::SWindowRequest window;
    windows::SCreateWindowV1 creation;
    windows::SAcquireWindowV1 secondary;
    if (acquisition && (rejection == EServiceStatus::success))
    {
        if (m_stopping) rejection = EServiceStatus::closing;
        else if (create && (!payload(command, creation) || !creation.is_valid()))
        {
            rejection = EServiceStatus::invalid_request;
        }
        else if (create && m_window.token.value)
        {
            rejection = EServiceStatus::occupied;
        }
        else if (create && (!m_next_window || (m_source_generation == UINT64_MAX)))
        {
            rejection = EServiceStatus::busy;
        }
        else if (!create && (!payload(command, secondary) || !secondary.is_valid()))
        {
            rejection = EServiceStatus::invalid_request;
        }
        else if (!create && (!secondary.window.value || (secondary.window.value != m_window.token.value)))
        {
            rejection = EServiceStatus::stale;
        }
        else if (!create && (m_window.snapshot.phase == EWindowPhase::closing))
        {
            rejection = EServiceStatus::closing;
        }
        else if (m_use_count == 32u)
        {
            rejection = EServiceStatus::busy;
        }
        if (rejection == EServiceStatus::success)
        {
            const auto slot = reserve(command, true);
            if (slot >= 0)
            {
                acquire(dispatched, create, slot, creation.mode, (create ? creation.interests : secondary.interests));
                return true;
            }
            rejection = EServiceStatus::busy;
        }
    }
    const auto slot = reserve(command, false);
    if (slot < 0) return false;
    if (rejection != EServiceStatus::success)
    {
        complete(slot, rejection);
        return true;
    }
    if (m_stopping)
    {
        complete(slot, EServiceStatus::closing);
        return true;
    }
    EServiceStatus status = EServiceStatus::unsupported;
    switch (opcode)
    {
        case EWindowCommand::window_ready:
        {
            windows::SWindowReady request;
            status = payload(command, request) ? ready(dispatched, request) : EServiceStatus::invalid_request;
            break;
        }
        case EWindowCommand::request_close:
        {
            if (!payload(command, window))
            {
                status = EServiceStatus::invalid_request;
            }
            else if (!window.window.value || (window.window.value != m_window.token.value))
            {
                status = EServiceStatus::stale;
            }
            else if (!holder(dispatched, false))
            {
                status = EServiceStatus::invalid_request;
            }
            else if (m_window.snapshot.phase == EWindowPhase::closing)
            {
                status = EServiceStatus::closing;
            }
            else
            {
                native_close();
                status = EServiceStatus::success;
            }
            break;
        }
        case EWindowCommand::answer_close:
        {
            windows::SAnswerClose request;
            if (!payload(command, request))
            {
                status = EServiceStatus::invalid_request;
            }
            else if (!request.window.value || (request.window.value != m_window.token.value))
            {
                status = EServiceStatus::stale;
            }
            else if (!holder(dispatched, true))
            {
                status = EServiceStatus::invalid_request;
            }
            else
            {
                status = m_window.answer_close(request);
                publish();
            }
            break;
        }
        default:
        {
            break;
        }
    }
    if ((opcode == EWindowCommand::window_ready) && (status == EServiceStatus::busy))
    {
        m_completions[slot] = {};
        return false;
    }
    complete(slot, status);
    return true;
}

void CPlatformRuntime::close_use(SWindowUse& use, const EServiceStatus status) noexcept
{
    if (!use.closing)
    {
        use.closing = true;
        use.clock_failed = m_clock.read(use.closing_awake).code != platform::threading::EWaitError::none;
        if (use.view.controller) close_window();
    }
    complete(use.completion, status);
}

bool CPlatformRuntime::message(const ::threading::CErasedPodMsg& message) noexcept
{
#if defined(MV_INPUT_ACCEPTANCE)
    acceptance::message(message);
#endif
    configuration_message(message);
    input_message(message);
    availability_message(message);
    services::ServiceBorrowControl control;
    services::ServiceRequestCancelled cancelled;
    if (message.copy_payload_to(control))
    {
        auto* const use = find(control.borrow);
        if (!use || (control.route.value != use->acquisition.command.route.value) ||
            (control.request.value != use->acquisition.command.request.value))
        {
            return true;
        }
        close_use(*use, EServiceStatus::closing);
        if (control.control == services::EServiceBorrowControl::consumer_quiescent)
        {
            use->quiescence = control.quiescence;
        }
    }
    else if (message.copy_payload_to(cancelled))
    {
        for (auto slot = m_uses.first_live(); slot >= 0; slot = m_uses.next_live(slot))
        {
            auto& use = *m_uses.get_object(slot);
            if ((use.acquisition.command.route.value == cancelled.route.value) &&
                (use.acquisition.command.request.value == cancelled.request.value))
            {
                close_use(use, EServiceStatus::cancelled);
            }
        }
    }
    return true;
}

void CPlatformRuntime::progress_uses() noexcept
{
    for (auto slot = m_uses.first_live(); slot >= 0;)
    {
        const auto next = m_uses.next_live(slot);
        auto& use = *m_uses.get_object(slot);
        if (m_stopping || (m_window.snapshot.phase == EWindowPhase::closing))
        {
            close_use(use, EServiceStatus::closing);
        }
        if (!use.closing && !use.ready)
        {
            const auto budget = use.budget.observe().status;
            if (budget == modules::EBudgetStatus::expired)
            {
                close_use(use, EServiceStatus::timed_out);
            }
            else if (budget == modules::EBudgetStatus::failed)
            {
                close_use(use, EServiceStatus::native_failure);
            }
            else if (!use.borrow.value && (budget != modules::EBudgetStatus::retry))
            {
                const services::SServiceBorrowOffer offer{ use.acquisition.command.route, use.acquisition.command.request,
                    { &use.view, sizeof(use.view), 1u } };
                const EServiceStatus status = m_services.prepare_borrow(&offer, &use.borrow);
                if ((status != EServiceStatus::success) && (status != EServiceStatus::busy))
                {
                    close_use(use, status);
                }
            }
        }
        const services::SServiceBorrowOffer pending_offer{ use.acquisition.command.route, use.acquisition.command.request,
            { &use.view, sizeof(use.view), 1u } };
        if (!use.borrow.value && m_services.preparing(pending_offer))
        {
            const EServiceStatus status = m_services.prepare_borrow(&pending_offer, &use.borrow);
            if (status == EServiceStatus::busy)
            {
                slot = next;
                continue;
            }
        }
        if (use.closing)
        {
            if (!use.retirement_started && use.borrow.value)
            {
                const EServiceStatus status = m_services.begin_borrow_retirement(use.borrow);
                if (status == EServiceStatus::success)
                {
                    use.retirement_started = true;
                }
                else if (status != EServiceStatus::busy)
                {
                    native_failure(static_cast<std::uint32_t>(status));
                }
            }
            std::uint64_t awake = 0u;
            const bool clock_ok = m_clock.read(awake).code == platform::threading::EWaitError::none;
            if (!use.diagnosed && (use.clock_failed || !clock_ok || (awake < use.closing_awake) || ((awake - use.closing_awake) >= 5000000000u)))
            {
                use.diagnosed = true;
                MV_LOG(error, "Platform: window use {} cleanup remains unresolved, provenance {}",
                    use.borrow.value, static_cast<std::uint32_t>(use.quiescence));
            }
            const bool cleanup = !use.borrow.value || (use.quiescence == services::EServiceQuiescence::never_published) ||
                (use.quiescence == services::EServiceQuiescence::relinquished);
            if (cleanup && m_services.retire_bindings(use.borrow) && (use.completion < 0) && !m_callback_depth && !m_native_depth)
            {
                use.notification = {};
                if (!use.borrow.value || (m_services.finish_borrow_retirement(use.borrow) == EServiceStatus::success))
                {
                    (void)m_uses.erase(slot);
                    --m_use_count;
                }
            }
        }
        slot = next;
    }
}

void CPlatformRuntime::publish(const bool invalidate) noexcept
{
    const windows::SWindowSnapshot& previous = m_window.published;
    const bool initial = !m_window.snapshot.revision;
    const std::uint32_t changes = m_window.changes(previous) | (invalidate ? windows::k_presentation : 0u);
    bool mandatory = initial || (previous.phase != m_window.snapshot.phase) ||
        (previous.failure != m_window.snapshot.failure) || (previous.close_request != m_window.snapshot.close_request);
    if (!mandatory && !changes) return;
    if (!m_window.publication.publish(m_window.snapshot, (initial || (changes & windows::k_presentation))))
    {
        m_window.close(UINT32_MAX);
        m_failed = m_stopping = mandatory = true;
    }
    m_window.published = m_window.snapshot;
    bool failed = false;
    for (auto slot = m_uses.first_live(); slot >= 0; slot = m_uses.next_live(slot))
    {
        auto& use = *m_uses.get_object(slot);
        if (!use.closing && (mandatory || (use.interests & changes)) &&
            use.notification.is_valid() && !use.notification.signal())
        {
            failed = true;
        }
    }
    if (failed && !m_window.snapshot.failure)
    {
        native_failure(static_cast<std::uint32_t>(EServiceStatus::delivery_failed));
        return;
    }
    availability_changed();
}

void CPlatformRuntime::close_window(const std::uint32_t failure) noexcept
{
    if ((m_window.snapshot.phase == EWindowPhase::closing) && (!failure || m_window.snapshot.failure))
    {
        return;
    }
    m_window.close(failure);
    publish();
}

void CPlatformRuntime::native_observation(const windows::SWindowObservation& value) noexcept
{
    if (!value.dpi)
    {
        native_failure(UINT32_MAX);
        return;
    }
    m_window.observe(value);
    publish();
}

void CPlatformRuntime::native_close() noexcept
{
    if (m_window.request_close()) publish();
}

void CPlatformRuntime::native_failure(const std::uint32_t error) noexcept
{
    m_failed = m_stopping = true;
    close_window(error ? error : UINT32_MAX);
}

modules::SRestrictionScope CPlatformRuntime::enter_native(const std::uint32_t reason) noexcept
{
    const modules::SRestrictionEnterResult entered = m_context.execution->enter_restriction(m_context.execution->native_context, { reason });
    if (entered.status != modules::ERestrictionStatus::success)
    {
        native_failure(static_cast<std::uint32_t>(EServiceStatus::native_failure));
        return {};
    }
    ++m_native_depth;
    return entered.scope;
}

void CPlatformRuntime::leave_native(const modules::SRestrictionScope scope) noexcept
{
    if (!scope.value || !m_native_depth)
    {
        native_failure(UINT32_MAX);
        return;
    }
    --m_native_depth;
    if (m_context.execution->leave_restriction(m_context.execution->native_context, scope) != modules::ERestrictionStatus::success)
    {
        native_failure(UINT32_MAX);
    }
}

void CPlatformRuntime::enter_native_callback() noexcept { ++m_callback_depth; }

void CPlatformRuntime::leave_native_callback() noexcept
{
    if (!m_callback_depth) native_failure(UINT32_MAX);
    else --m_callback_depth;
}

void CPlatformRuntime::enter_modal(const bool menu) noexcept
{
    const auto index = menu ? 1u : 0u;
    if (m_modal_depth[index] == 8u)
    {
        native_failure(UINT32_MAX);
        return;
    }
    const modules::SRestrictionEnterResult scope = m_context.execution->enter_restriction(m_context.execution->native_context, { menu ? 4u : 3u });
    if (scope.status != modules::ERestrictionStatus::success)
    {
        native_failure(UINT32_MAX);
        return;
    }
    m_modal[index][m_modal_depth[index]++] = scope.scope;
    input_eligibility();
}

void CPlatformRuntime::leave_modal(const bool menu) noexcept
{
    const auto index = menu ? 1u : 0u;
    if (!m_modal_depth[index])
    {
        native_failure(UINT32_MAX);
        return;
    }
    const auto scope = m_modal[index][--m_modal_depth[index]];
    input_eligibility();
    if (m_context.execution->leave_restriction(m_context.execution->native_context, scope) != modules::ERestrictionStatus::success)
    {
        native_failure(UINT32_MAX);
    }
}

bool CPlatformRuntime::cancelling() const noexcept
{
    return m_cancel_native || m_stopping || (m_window.snapshot.phase == EWindowPhase::closing);
}

bool CPlatformRuntime::maintain_native() noexcept
{
    if (m_maintaining) return cancelling();
    m_maintaining = true;
    const modules::SHostMaintenanceResult result = m_context.execution->maintain_host(m_context.execution->native_context);
    if (result.status != modules::EMaintenanceStatus::success)
    {
        native_failure(UINT32_MAX);
    }
    if (result.cancel_native) m_cancel_native = true;
    m_maintaining = false;
    return cancelling();
}

void CPlatformRuntime::progress_window() noexcept
{
    if (!m_window.token.value || (m_window.snapshot.phase != EWindowPhase::closing) || m_use_count || m_inputs[0] ||
        m_native_depth || m_callback_depth || m_modal_depth[0] || m_modal_depth[1] || m_window.destruction_failed)
    {
        return;
    }
    if (m_window.native.live())
    {
        const auto scope = enter_native(2u);
        if (!scope.value) return;
        const bool destroyed = m_adapter.destroy(m_window.native);
        leave_native(scope);
        if (!destroyed || m_window.native.live())
        {
            m_window.destruction_failed = true;
            native_failure(m_window.native.error);
            return;
        }
    }
    m_window.native.wait_source = {};
    m_window.token = {};
    m_creator_ready = false;
    availability_changed();
}

bool CPlatformRuntime::stopped() const noexcept
{
    return (!m_prepare_token || m_ordinary_stop) && local_resources_settled() &&
        (!m_report_requested || (m_report_retired && (!m_report_stop_sent || m_report_stop_result)));
}

bool CPlatformRuntime::local_resources_settled() const noexcept
{
    if (m_command_count || !m_services.idle())
    {
        return false;
    }
#if defined(MV_INPUT_ACCEPTANCE)
    if (!acceptance::retired()) return false;
#endif
    if (m_preparation.configuration >= 0) return false;
    for (const SConfiguration& configuration : m_configurations)
    {
        if (configuration.data) return false;
    }
    if (!m_stopping || m_window.token.value || m_use_count || m_controllers.state || m_native_depth || m_callback_depth ||
        m_modal_depth[0] || m_modal_depth[1])
    {
        return false;
    }
    for (const TInstance<CInputConnection>& connection : m_inputs)
    {
        if (connection) return false;
    }
    for (const TInstance<SCatalogueUse>& use : m_catalogues)
    {
        if (use) return false;
    }
    for (const TInstance<SWindowAvailabilityUse>& use : m_availability_uses)
    {
        if (use) return false;
    }
    for (const auto& completion : m_completions)
    {
        if (completion.live)
        {
            return false;
        }
    }
    return true;
}

void CPlatformRuntime::progress(modules::SExecutionProgress& progress) const noexcept
{
    progress = {};
    progress.ready = (m_report_ready && !m_stopping && !m_failed) ? 1u : 0u;
    progress.work_complete = stopped() ? 1u : 0u;
    if (m_prepare_token)
    {
        progress.preparation = m_prepare_token;
        const bool prepared = m_membership_settled && (!m_report_member.value || m_report_prepared || m_report_retired) &&
            local_resources_settled();
        progress.disposition = prepared ? modules::EPreparationDisposition::complete : modules::EPreparationDisposition::pending;
    }
    progress.work_pending = (m_window.native.handle && m_window.native.work_pending && !m_window.destruction_failed) ? 1u : 0u;
    if (m_configuration_runnable) progress.work_pending = 1u;
    if (m_desktop.runnable()) progress.work_pending = 1u;
    if (m_controllers.work_pending) progress.work_pending = 1u;
    for (const TInstance<CInputConnection>& connection : m_inputs)
    {
        if (connection && (connection->snapshot().phase != input::EPhase::closing) &&
            (!connection->mapper().prepared() || connection->mapper().pending()))
        {
            progress.work_pending = 1u;
        }
    }
    if (m_window.native.handle && !m_window.destruction_failed)
    {
        progress.native_source = m_window.native.wait_source;
    }
    progress.stop_requested = m_host_stop ? 1u : 0u;
    progress.error_code = m_failed ? 1u : 0u;
}

static constexpr std::int32_t k_create_report_child = 0;
static constexpr std::int32_t k_stop_report_child = 1;

void CPlatformRuntime::service_report_child() noexcept
{
    modules::SExecutionIntent intent;
    if (m_prepare_report.value)
    {
        intent.kind = modules::SExecutionIntent::EKind::prepare_child;
        intent.endpoint = m_prepare_report;
        intent.aggregate = m_prepare_aggregate;
        intent.correlation = 2;
    }
    else if (m_started && !m_stopping && !m_work_closed && !m_report_requested)
    {
        intent.kind = modules::SExecutionIntent::EKind::create_child;
        intent.correlation = k_create_report_child;
        intent.child = { &CReportCapture::descriptor(), &m_report_config, thread_ids::platform_report };
    }
    else if ((m_ordinary_stop || (m_failed && !m_prepare_token)) && m_report_child.value && !m_report_retired && !m_report_stop_sent)
    {
        intent.kind = modules::SExecutionIntent::EKind::stop_child;
        intent.correlation = k_stop_report_child;
        intent.endpoint = m_report_child;
    }
    else return;
    const modules::ESubmission status = m_communication.submit(intent);
    if (status == modules::ESubmission::busy) return;
    if (!modules::accepted(status)) m_failed = true;
    else if (m_prepare_report.value) m_prepare_report = {};
    else if (intent.kind == modules::SExecutionIntent::EKind::stop_child) m_report_stop_sent = true;
    else m_report_requested = true;
}

void CPlatformRuntime::report_child_notice(const modules::SInvocation& invocation) noexcept
{
    using modules::EExecutionEvent;
    const auto& notice = invocation.notification;
    if (invocation.event == EExecutionEvent::child_created)
    {
        if ((notice.correlation != k_create_report_child) || !m_report_requested || m_report_child.value)
        {
            m_failed = true;
            return;
        }
        if (notice.status != EServiceStatus::success)
        {
            m_report_retired = true;
            if (!m_stopping && !m_work_closed) m_failed = true;
        }
        else
        {
            m_report_child = notice.first;
            if (m_report_member.value && (m_report_member.value != m_report_child.value)) m_failed = true;
        }
        return;
    }
    if (!m_report_child.value || (notice.first.value != m_report_child.value))
    {
        m_failed = true;
        return;
    }
    if (invocation.event == EExecutionEvent::child_stop_result)
    {
        m_report_stop_result = true;
        if ((notice.correlation != k_stop_report_child) || !m_report_stop_sent ||
            ((notice.status != EServiceStatus::success) && (notice.status != EServiceStatus::stale)))
        {
            m_failed = true;
        }
        return;
    }
    if ((notice.correlation != k_create_report_child) || (notice.status != EServiceStatus::success)) m_failed = true;
    if (invocation.event == EExecutionEvent::child_ready) m_report_ready = true;
    if ((invocation.event == EExecutionEvent::child_ended) && !m_stopping) m_failed = true;
    if (invocation.event == EExecutionEvent::child_retired) m_report_retired = true;
}

void CPlatformRuntime::begin_stop(modules::SExecutionProgress& result) noexcept
{
    m_stopping = true;
    service_report_child();
#if defined(MV_INPUT_ACCEPTANCE)
    acceptance::progress(*this, true);
#endif
    cancel_configuration(EServiceStatus::closing);
    m_configuration_runnable = (m_preparation.configuration >= 0);
    for (const SConfiguration& configuration : m_configurations)
    {
        if (configuration.data) m_configuration_runnable = true;
    }
    close_window();
    progress_uses();
    progress_inputs();
    progress_catalogues();
    progress_availability();
    progress_controllers(0u);
    flush_completions();
    progress_window();
    progress(result);
}

void CPlatformRuntime::service_async(const std::uint64_t time_budget_ns, modules::SExecutionProgress& result) noexcept
{
#if defined(MV_INPUT_ACCEPTANCE)
    acceptance::pump_begin(*this);
#endif
    result = {};
    std::uint64_t start = 0u;
    const bool clock_valid = m_clock.read(start).code == platform::threading::EWaitError::none;
    if (!clock_valid) native_failure(UINT32_MAX);
    const auto limit = (time_budget_ns < 2000000u) ? time_budget_ns : 2000000u;
    const auto remaining = [&]() noexcept -> std::uint64_t
    {
        std::uint64_t now = 0u;
        if (!clock_valid || (m_clock.read(now).code != platform::threading::EWaitError::none) || (now < start))
        {
            native_failure(UINT32_MAX);
            return 0u;
        }
        return ((now - start) < limit) ? (limit - (now - start)) : 0u;
    };
    flush_completions();
    progress_uses();
    progress_inputs();
    const auto dispatch = [&]() noexcept
    {
        if (!m_window.native.handle || m_window.destruction_failed)
        {
            return;
        }
        const std::uint64_t available = remaining();
        const std::uint64_t budget = std::min(available >> 1u, UINT64_C(500000));
        if (!budget) return;
        const auto scope = enter_native(1u);
        if (!scope.value) return;
        if (!m_adapter.dispatch(m_window.native, budget))
        {
            native_failure(m_window.native.error);
        }
        leave_native(scope);
    };
    m_native_first = !m_native_first;
    if (!m_native_first) progress_controllers(std::min((remaining() >> 1u), UINT64_C(500000)));
    if (!m_native_first) progress_mappers(std::min(remaining(), UINT64_C(250000)));
    if (m_native_first) dispatch();
    bool command_blocked = false;
    for (std::uint32_t count = 0u; (count < 64u) && m_command_count && remaining(); ++count)
    {
        if (!command(m_pending_commands[m_command_head]))
        {
            command_blocked = true;
            break;
        }
        m_pending_commands[m_command_head] = {};
        m_command_head = (m_command_head + 1u) & 255u;
        --m_command_count;
    }
    progress_uses();
    progress_inputs();
    flush_completions();
    if (!m_native_first) dispatch();
    if (m_native_first) progress_controllers(std::min(remaining(), UINT64_C(500000)));
    if (m_native_first) progress_mappers(remaining());
    progress_uses();
    progress_inputs();
    progress_window();
    progress_configurations(remaining());
    service_report_child();
    progress_catalogues();
    progress_availability();
    progress(result);
    if (m_command_count && !command_blocked)
    {
        result.work_pending = 1u;
    }
#if defined(MV_INPUT_ACCEPTANCE)
    acceptance::progress(*this, m_stopping);
    acceptance::pump_end();
#endif
}

void CPlatformRuntime::receive(const ::threading::CErasedPodMsg& incoming) noexcept
{
    if (m_services.receive(incoming)) return;
    services::ServiceCommand dispatched;
    if (incoming.copy_payload_to(dispatched))
    {
        if (!dispatched.operation || !dispatched.descriptor || (m_command_count == 256u))
        {
            m_failed = true;
            return;
        }
        m_pending_commands[(m_command_head + m_command_count) & 255u] = *dispatched.descriptor;
        ++m_command_count;
    }
    else (void)message(incoming);
}

modules::EExecutionStatus CPlatformRuntime::handle(const modules::SInvocation& invocation, modules::SExecutionProgress& result) noexcept
{
    const bool failed_before = m_failed;
    result = {};
    switch (invocation.event)
    {
        case modules::EExecutionEvent::start:
        case modules::EExecutionEvent::service_async:
        {
            if (invocation.event == modules::EExecutionEvent::start) m_started = true;
            service_async(invocation.time_budget_ns, result);
            break;
        }
        case modules::EExecutionEvent::message:
        {
            if (!invocation.source.is_host() || !invocation.message) m_failed = true;
            else receive(*invocation.message);
            progress(result);
            result.work_pending = 1u;
            break;
        }
        case modules::EExecutionEvent::prepare_shutdown:
        {
            m_prepare_token = invocation.notification.preparation;
            m_prepare_aggregate = invocation.notification.aggregate;
            begin_stop(result);
            result.work_pending = 1u;
            break;
        }
        case modules::EExecutionEvent::stop:
        {
            m_ordinary_stop = true;
            begin_stop(result);
            result.work_pending = 1u;
            break;
        }
        case modules::EExecutionEvent::child_created:
        case modules::EExecutionEvent::child_ready:
        case modules::EExecutionEvent::child_ended:
        case modules::EExecutionEvent::child_retired:
        case modules::EExecutionEvent::child_stop_result:
        {
            report_child_notice(invocation);
            progress(result);
            result.work_pending = 1u;
            break;
        }
        case modules::EExecutionEvent::admission_closed:
        {
            m_work_closed = true;
#if defined(MV_INPUT_ACCEPTANCE)
            if ((invocation.notification.scope == modules::EPreparationScope::global) && !acceptance::observed_global_closure()) m_failed = true;
#endif
            progress(result);
            break;
        }
        case modules::EExecutionEvent::preparation_member:
        {
            if ((m_prepare_aggregate != invocation.notification.aggregate) ||
                (m_report_child.value && (invocation.notification.first.value != m_report_child.value))) m_failed = true;
            m_report_member = m_prepare_report = invocation.notification.first;
            service_report_child();
            progress(result);
            break;
        }
        case modules::EExecutionEvent::membership_settled:
        {
            m_membership_settled = invocation.notification.aggregate == m_prepare_aggregate;
            if (!m_membership_settled) m_failed = true;
            progress(result);
            break;
        }
        case modules::EExecutionEvent::child_prepare_result:
        {
            m_report_prepared = (invocation.notification.status == EServiceStatus::success) &&
                (invocation.notification.first.value == m_report_member.value) &&
                (invocation.notification.aggregate == m_prepare_aggregate) && invocation.notification.preparation;
            if (!m_report_prepared) m_failed = true;
            progress(result);
            break;
        }
        case modules::EExecutionEvent::provider_admission_closed:
        {
            progress(result);
            break;
        }
        default:
        {
            progress(result);
            break;
        }
    }
    return (!failed_before && m_failed) ? modules::EExecutionStatus::failed : modules::EExecutionStatus::success;
}

}   //  namespace platform::runtime
