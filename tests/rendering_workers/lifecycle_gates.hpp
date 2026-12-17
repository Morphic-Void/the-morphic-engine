
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    lifecycle_gates.hpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    05 Dec 26
//
//  Bounded fixture interception of late creation and one admitted terminal result.

#pragma once

// Included by the fixture translation unit after defining its domain workers.
namespace render_worker_tests
{

static std::atomic<bool> s_sender_prepared{}, s_creating_late{};
static bool s_release_creation{};

template<typename Domain>
class TObservedWorker final
{
    using Actual = rendering::TRenderWorker<Domain, CNativePeer>;
    static constexpr bool prep = Domain::k_thread == thread_ids::render_prep;

public:
    explicit TObservedWorker(const modules::SExecutionContext& context) noexcept : m_instance{ context.instance }, m_endpoint{ context.endpoint } {}
    static modules::EExecutionStatus MV_STD_ABI_CALL create(const modules::SExecutionContext* const context, void** const runtime) noexcept
    {
        using modules::EExecutionStatus;
        if (!context || !runtime)
        {
            return EExecutionStatus::invalid_argument;
        }
        if (!prep && scenario("render-workers-late-create"))
        {
            std::unique_lock<std::mutex> lock{ s_gate.mutex };
            MV_LOG(info, "Worker fixture holding admitted creation endpoint {}", context->endpoint.value);
            s_creating_late.store(true, std::memory_order_release);
            if (!s_gate.changed.wait_for(lock, std::chrono::seconds{ 5 }, [] { return s_release_creation; }))
            {
                return EExecutionStatus::failed;
            }
            MV_LOG(info, "Worker fixture returning late creation endpoint {}", context->endpoint.value);
        }
        *runtime = modules::TExecutionInstance<TObservedWorker>::create(*context);
        if (!*runtime) return EExecutionStatus::failed;
        TObservedWorker& self = *modules::TExecutionInstance<TObservedWorker>::get(*runtime);
        const EExecutionStatus status = Actual::create(context, &self.m_inner);
        if (status != EExecutionStatus::success)
        {
            modules::TExecutionInstance<TObservedWorker>::destroy(*runtime);
            *runtime = nullptr;
        }
        return status;
    }
    static modules::EExecutionStatus MV_STD_ABI_CALL handle(void* const runtime, const modules::SInvocation* const invocation,
        modules::SExecutionProgress* const progress) noexcept
    {
        if (!runtime || !modules::valid_execution_call(invocation, progress))
        {
            return modules::EExecutionStatus::invalid_argument;
        }
        using modules::EExecutionEvent;
        using modules::EExecutionStatus;
        TObservedWorker& self = *modules::TExecutionInstance<TObservedWorker>::get(runtime);
        modules::SInvocation delivered = *invocation;
        if (!prep && scenario("render-workers-child-first") && !self.m_held_once &&
            (invocation->event == EExecutionEvent::message) && invocation->message &&
            (invocation->source.kind == connections::SSource::EKind::direct) && invocation->message->is_payload_a<PeerWorkResult>())
        {
            self.m_held_once = self.m_held = true;
            self.m_message = *invocation->message;
            self.m_source = invocation->source;
            MV_LOG(info, "Worker fixture holding admitted result endpoint {} token {} slot {}", self.m_endpoint.value,
                self.m_source.connection.value, self.m_message.query_async_slot());
            delivered = {};
            delivered.event = EExecutionEvent::service_async;
        }
        if (self.m_held && self.m_receiver_pending && s_sender_prepared.load(std::memory_order_acquire))
        {
            modules::SInvocation result;
            result.event = EExecutionEvent::message;
            result.message = &self.m_message;
            result.source = self.m_source;
            MV_LOG(info, "Worker fixture delivering held result endpoint {} token {} slot {}", self.m_endpoint.value,
                self.m_source.connection.value, self.m_message.query_async_slot());
            const EExecutionStatus status = Actual::handle(self.m_inner, &result, progress);
            if (status != EExecutionStatus::success)
            {
                return status;
            }
            self.m_held = false;
            MV_LOG(info, "Worker fixture consumed held result endpoint {} token {} slot {}", self.m_endpoint.value,
                self.m_source.connection.value, self.m_message.query_async_slot());
        }
        const EExecutionStatus status = Actual::handle(self.m_inner, &delivered, progress);
        if (!prep && self.m_held && !self.m_receiver_pending && progress->preparation &&
            (progress->disposition == modules::EPreparationDisposition::pending))
        {
            self.m_receiver_pending = true;
            MV_LOG(info, "Worker fixture receiver pending with held result endpoint {} preparation {}",
                self.m_endpoint.value, progress->preparation);
        }
        if (prep && progress->preparation && (progress->disposition == modules::EPreparationDisposition::complete))
        {
            s_sender_prepared.store(true, std::memory_order_release);
        }
        // The fixture Executive releases first use only after it observes module readiness.
        if (self.m_waiting_for_use && scenario("render-workers-platform"))
        {
            self.m_waiting_for_use = !fixture_signal(self.m_instance, "use-platform", false);
            // One more service turn crosses the read/publish race at the gate.
            progress->next_wake_ns = 1000000u;
        }
        if (self.m_held) progress->next_wake_ns = 1000000u;
        return status;
    }
    static modules::EExecutionStatus MV_STD_ABI_CALL destroy(void* const runtime) noexcept
    {
        TObservedWorker& self = *modules::TExecutionInstance<TObservedWorker>::get(runtime);
        if (self.m_held)
        {
            return modules::EExecutionStatus::failed;
        }
        const auto status = Actual::destroy(self.m_inner);
        if (status == modules::EExecutionStatus::success) modules::TExecutionInstance<TObservedWorker>::destroy(runtime);
        return status;
    }
    static const modules::SExecutionV1& descriptor() noexcept
    {
        static const modules::SExecutionV1 descriptor{ sizeof(modules::SExecutionV1), 1u, 0u, &create, &handle, &destroy };
        return descriptor;
    }
private:
    const modules::SModuleInstance m_instance;
    const services::SClientToken m_endpoint;
    void* m_inner{};
    threading::CErasedPodMsg m_message;
    connections::SSource m_source;
    bool m_held{}, m_held_once{}, m_receiver_pending{}, m_waiting_for_use{ true };
};

class CObservedCoordinator final
{
public:
    explicit CObservedCoordinator(const modules::SExecutionContext& context) noexcept
        : m_instance{ context.instance }, m_communication{ *context.communication } {}
    static modules::EExecutionStatus MV_STD_ABI_CALL create(const modules::SExecutionContext* const context, void** const runtime) noexcept
    {
        using modules::EExecutionStatus;
        if (!context || !runtime || !context->communication)
        {
            return EExecutionStatus::invalid_argument;
        }
        *runtime = modules::TExecutionInstance<CObservedCoordinator>::create(*context);
        if (!*runtime) return EExecutionStatus::failed;
        CObservedCoordinator& self = *modules::TExecutionInstance<CObservedCoordinator>::get(*runtime);
        const EExecutionStatus status = rendering::rendering_coordinator().create(context, &self.m_inner);
        if (status != EExecutionStatus::success)
        {
            modules::TExecutionInstance<CObservedCoordinator>::destroy(*runtime);
            *runtime = nullptr;
        }
        return status;
    }
    static modules::EExecutionStatus MV_STD_ABI_CALL handle(void* const runtime, const modules::SInvocation* const invocation,
        modules::SExecutionProgress* const progress) noexcept
    {
        if (!runtime || !modules::valid_execution_call(invocation, progress))
        {
            return modules::EExecutionStatus::invalid_argument;
        }
        using modules::EExecutionEvent;
        using modules::EExecutionStatus;
        CObservedCoordinator& self = *modules::TExecutionInstance<CObservedCoordinator>::get(runtime);
        modules::SInvocation delivered = *invocation;
        const modules::SExecutionNotification& notice = invocation->notification;
        if (scenario("render-workers-late-create") && (invocation->event == EExecutionEvent::prepare_shutdown))
        {
            std::lock_guard<std::mutex> lock{ s_gate.mutex };
            MV_LOG(info, "Worker fixture releasing late creation during prepare token {}", notice.preparation);
            s_release_creation = true;
            s_gate.changed.notify_one();
        }
        if ((invocation->event == EExecutionEvent::connection_result) && scenario("render-workers-child-first") &&
            (notice.connection_status == connections::EStatus::success))
        {
            self.m_target = notice.first;
        }
        if ((invocation->event == EExecutionEvent::child_prepare_result) && (notice.correlation == 80))
        {
            if (!self.m_requested || (notice.first.value != self.m_target.value) || (notice.instance.value != self.m_instance.value) ||
                notice.aggregate || !notice.preparation || (notice.status != services::EServiceStatus::success))
            {
                return EExecutionStatus::failed;
            }
            MV_LOG(info, "Worker fixture child-only prepared endpoint {} token {}", notice.first.value, notice.preparation);
            if (!fixture_signal(self.m_instance, "child-prepared", true))
            {
                return EExecutionStatus::failed;
            }
            delivered = {};
            delivered.event = EExecutionEvent::service_async;
        }
        const auto status = rendering::rendering_coordinator().handle(self.m_inner, &delivered, progress);
        if (status != EExecutionStatus::success)
        {
            return status;
        }
        if (self.m_target.value && !self.m_requested)
        {
            modules::SExecutionIntent prepare;
            prepare.kind = modules::SExecutionIntent::EKind::prepare_child;
            prepare.endpoint = self.m_target;
            prepare.correlation = 80;
            const auto submission = self.m_communication.submit(prepare);
            self.m_requested = modules::accepted(submission);
            if ((submission != modules::ESubmission::accepted) && (submission != modules::ESubmission::busy))
            {
                return EExecutionStatus::failed;
            }
        }
        if (scenario("render-workers-late-create") && !self.m_shutdown)
        {
            if (s_creating_late.load(std::memory_order_acquire))
            {
                modules::SExecutionIntent stop;
                stop.kind = modules::SExecutionIntent::EKind::stop_module;
                const modules::ESubmission submitted = self.m_communication.submit(stop);
                self.m_shutdown = modules::accepted(submitted);
                if ((submitted != modules::ESubmission::accepted) && (submitted != modules::ESubmission::busy))
                {
                    return EExecutionStatus::failed;
                }
            }
            else progress->next_wake_ns = 1000000u;
        }
        return EExecutionStatus::success;
    }
    static modules::EExecutionStatus MV_STD_ABI_CALL destroy(void* const runtime) noexcept
    {
        CObservedCoordinator& self = *modules::TExecutionInstance<CObservedCoordinator>::get(runtime);
        const auto status = rendering::rendering_coordinator().destroy(self.m_inner);
        if (status == modules::EExecutionStatus::success) modules::TExecutionInstance<CObservedCoordinator>::destroy(runtime);
        return status;
    }

private:
    const modules::SModuleInstance m_instance;
    const modules::CCommunication m_communication;
    void* m_inner{};
    services::SClientToken m_target;
    bool m_requested{}, m_shutdown{};
};

}   //  namespace render_worker_tests
