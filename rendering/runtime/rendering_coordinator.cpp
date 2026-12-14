
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    rendering_coordinator.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    05 Dec 26
//
//  Host-pumped ownership of the two required workers and their preparation barrier.

#include "runtime/rendering_execution.hpp"
#include "framework/module/TExecutionInstance.hpp"
#include "framework/module/module_binding_context.hpp"
#include "debug/macros.hpp"

namespace rendering
{

using modules::EExecutionEvent;
using modules::EExecutionStatus;
using modules::SExecutionIntent;
using modules::SExecutionNotification;

class CRenderingCoordinator final
{
public:
    explicit CRenderingCoordinator(const modules::SExecutionContext& context) noexcept
        : m_communication{ *context.communication }, m_instance{ context.instance }, m_endpoint{ context.endpoint }
    {
        m_children[0].configuration = { m_instance, thread_ids::render_prep };
        m_children[1].configuration = { m_instance, thread_ids::rendering };
    }

    static EExecutionStatus MV_STD_ABI_CALL create(const modules::SExecutionContext* const context, void** const output) noexcept;
    static EExecutionStatus MV_STD_ABI_CALL handle(void* const runtime, const modules::SInvocation* const invocation,
        modules::SExecutionProgress* const progress) noexcept;
    static EExecutionStatus MV_STD_ABI_CALL destroy(void* const runtime) noexcept;

private:
    enum class EControl { idle, submitted, settled };

    struct SChild
    {
        SWorkerConfiguration configuration;
        EControl creation{}, preparation{}, stop{};
        services::SClientToken endpoint, member;
        std::uint64_t preparation_token{};
        bool created{}, ready{}, prepared{}, ended{}, retired{};
    };

    void submit(const SExecutionIntent& intent, EControl& control) noexcept;
    void advance() noexcept;
    bool notify(const EExecutionEvent event, const SExecutionNotification& notice) noexcept;
    bool child_notice(const EExecutionEvent event, const SExecutionNotification& notice) noexcept;
    bool prepared() const noexcept;
    bool complete() const noexcept;

    const modules::CCommunication m_communication;
    const modules::SModuleInstance m_instance;
    const services::SClientToken m_endpoint;
    SChild m_children[2];
    EControl m_connect{};
    connections::SToken m_connection;
    std::uint64_t m_preparation{}, m_aggregate{}, m_revision{};
    bool m_members_settled{}, m_closed{}, m_stopping{}, m_failed{};
};

EExecutionStatus MV_STD_ABI_CALL CRenderingCoordinator::create(const modules::SExecutionContext* const context,
    void** const output) noexcept
{
    if (!context || !output || !context->communication || !context->instance.value || !context->endpoint.value ||
        (context->size != sizeof(*context)) || (context->version != 1u) ||
        (context->address != system_ids::ops::make_system_id(module_ids::rendering, thread_ids::host)) ||
        !modules::is_thread_context_ready(context))
    {
        return EExecutionStatus::invalid_argument;
    }
    *output = modules::TExecutionInstance<CRenderingCoordinator>::create(*context);
    return *output ? EExecutionStatus::success : EExecutionStatus::failed;
}

void CRenderingCoordinator::submit(const SExecutionIntent& intent, EControl& control) noexcept
{
    const modules::ESubmission status = m_communication.submit(intent);
    if (modules::accepted(status)) control = EControl::submitted;
    else if (status == modules::ESubmission::busy) return;
    else if ((status == modules::ESubmission::closed) &&
        ((intent.kind == SExecutionIntent::EKind::create_child) || (intent.kind == SExecutionIntent::EKind::connect)))
    {
        m_closed = true;
        return;
    }
    if (status != modules::ESubmission::accepted) m_failed = true;
}

bool CRenderingCoordinator::prepared() const noexcept
{
    if (!m_preparation || !m_members_settled || (m_connect == EControl::submitted))
    {
        return false;
    }
    for (const SChild& child : m_children)
    {
        if ((child.creation == EControl::submitted) || (child.member.value != child.endpoint.value) ||
            (child.created && !child.prepared))
        {
            return false;
        }
    }
    return true;
}

bool CRenderingCoordinator::complete() const noexcept
{
    if (!m_stopping || (m_connect == EControl::submitted))
    {
        return false;
    }
    for (const SChild& child : m_children)
    {
        if ((child.creation == EControl::submitted) || (child.created && !child.retired) ||
            (child.preparation == EControl::submitted) || (child.stop == EControl::submitted))
        {
            return false;
        }
    }
    return true;
}

void CRenderingCoordinator::advance() noexcept
{
    const bool stopping_pair = m_stopping && prepared();
    for (std::int32_t index = 0; index < 2; ++index)
    {
        SChild& child = m_children[index];
        SExecutionIntent intent;
        if (!m_closed && !m_failed && (child.creation == EControl::idle))
        {
            intent.kind = SExecutionIntent::EKind::create_child;
            intent.correlation = index;
            intent.child.thread = child.configuration.thread;
            intent.child.context = &child.configuration;
            intent.child.descriptor = (index == 0) ? &render_prep_execution() : &rendering_execution();
            intent.child.designated_service = (index == 0) ? 1u : 0u;
            submit(intent, child.creation);
        }
        if (child.created && child.member.value && !child.ended && (child.preparation == EControl::idle) && !m_stopping)
        {
            intent.kind = SExecutionIntent::EKind::prepare_child;
            intent.correlation = 3 + index;
            intent.endpoint = child.endpoint;
            intent.aggregate = m_aggregate;
            submit(intent, child.preparation);
        }
        if (stopping_pair && child.created && !child.ended && (child.stop == EControl::idle))
        {
            intent.kind = SExecutionIntent::EKind::stop_child;
            intent.correlation = 5 + index;
            intent.endpoint = child.endpoint;
            submit(intent, child.stop);
        }
    }
    if (!m_closed && !m_failed && (m_connect == EControl::idle) && m_children[0].ready && m_children[1].ready)
    {
        SExecutionIntent intent;
        intent.kind = SExecutionIntent::EKind::connect;
        intent.correlation = 2;
        intent.pod_admission = connections::EPodAdmission::same_module_structural;
        intent.first = system_ids::ops::make_system_id(module_ids::rendering, thread_ids::render_prep);
        intent.second = system_ids::ops::make_system_id(module_ids::rendering, thread_ids::rendering);
        submit(intent, m_connect);
    }
}

bool CRenderingCoordinator::child_notice(const EExecutionEvent event, const SExecutionNotification& notice) noexcept
{
    const bool preparation = event == EExecutionEvent::child_prepare_result;
    const bool stop = event == EExecutionEvent::child_stop_result;
    const std::int32_t base = preparation ? 3 : (stop ? 5 : 0);
    if ((notice.correlation < base) || (notice.correlation >= (base + 2)))
    {
        return false;
    }
    SChild& child = m_children[notice.correlation - base];
    const bool success = notice.status == services::EServiceStatus::success;
    if (event == EExecutionEvent::child_created)
    {
        if ((child.creation != EControl::submitted) || (success != (notice.first.value != 0u)) ||
            (success && ((notice.first.value == m_endpoint.value) ||
                (notice.first.value == m_children[1 - notice.correlation].endpoint.value) ||
                (child.member.value && (notice.first.value != child.member.value)))))
        {
            return false;
        }
        child.creation = EControl::settled;
        child.created = success;
        child.endpoint = notice.first;
        return success || (m_closed && (notice.status == services::EServiceStatus::closing));
    }
    if (!child.created || (notice.first.value != child.endpoint.value))
    {
        return false;
    }
    if (preparation)
    {
        if ((child.preparation != EControl::submitted) || (notice.aggregate != m_aggregate) ||
            (notice.instance.value != m_instance.value) || (success && (!notice.preparation ||
                (child.preparation_token && (child.preparation_token != notice.preparation)))))
        {
            return false;
        }
        child.preparation = EControl::settled;
        child.preparation_token = notice.preparation;
        child.prepared = success;
        MV_LOG(info, "Rendering worker prepared endpoint {} token {} aggregate {} status {}", notice.first.value,
            notice.preparation, notice.aggregate, static_cast<unsigned>(notice.status));
        return success;
    }
    if (stop)
    {
        if (child.stop != EControl::submitted) return false;
        child.stop = EControl::settled;
        return success || m_failed;
    }
    if (!success) return false;
    switch (event)
    {
        case EExecutionEvent::child_ready:
        {
            if (child.ready || child.ended)
            {
                return false;
            }
            child.ready = true;
            return true;
        }
        case EExecutionEvent::child_ended:
        {
            if (child.ended) return false;
            child.ended = true;
            return m_stopping || m_failed;
        }
        case EExecutionEvent::child_retired:
        {
            if (!child.ended || child.retired)
            {
                return false;
            }
            child.retired = true;
            return true;
        }
        default:
        {
            return false;
        }
    }
}

bool CRenderingCoordinator::notify(const EExecutionEvent event, const SExecutionNotification& notice) noexcept
{
    switch (event)
    {
        case EExecutionEvent::start:
        case EExecutionEvent::provider_admission_closed:
        case EExecutionEvent::dependency_unavailable:
        case EExecutionEvent::service_async:
        {
            return true;
        }
        case EExecutionEvent::admission_closed:
        {
            m_closed = true;
            return true;
        }
        case EExecutionEvent::prepare_shutdown:
        {
            if (m_preparation || !notice.preparation || !notice.aggregate ||
                (notice.instance.value != m_instance.value) || (notice.first.value != m_endpoint.value))
            {
                return false;
            }
            m_closed = true;
            m_preparation = notice.preparation;
            m_aggregate = notice.aggregate;
            return true;
        }
        case EExecutionEvent::preparation_member:
        {
            if (!m_preparation || m_members_settled || (notice.aggregate != m_aggregate) ||
                (notice.instance.value != m_instance.value) || (notice.revision != (m_revision + 1u)) || !notice.first.value)
            {
                return false;
            }
            for (SChild& child : m_children)
            {
                if (child.configuration.thread != notice.thread)
                {
                    continue;
                }
                if (child.member.value || (child.created && (child.endpoint.value != notice.first.value)))
                {
                    return false;
                }
                child.member = notice.first;
                child.preparation_token = notice.preparation;
                m_revision = notice.revision;
                return true;
            }
            return false;
        }
        case EExecutionEvent::membership_settled:
        {
            if (!m_preparation || m_members_settled || (notice.aggregate != m_aggregate) ||
                (notice.instance.value != m_instance.value) || (notice.revision != m_revision))
            {
                return false;
            }
            m_members_settled = true;
            return true;
        }
        case EExecutionEvent::connection_result:
        {
            if ((m_connect != EControl::submitted) || (notice.correlation != 2))
            {
                return false;
            }
            m_connect = EControl::settled;
            if (notice.connection_status != connections::EStatus::success)
            {
                return m_closed && ((notice.connection_status == connections::EStatus::closing) ||
                    (notice.connection_status == connections::EStatus::cancelled) ||
                    (notice.connection_status == connections::EStatus::rejected));
            }
            if (!notice.connection.value || (notice.first.value != m_children[0].endpoint.value) ||
                (notice.second.value != m_children[1].endpoint.value))
            {
                return false;
            }
            m_connection = notice.connection;
            MV_LOG(info, "Rendering workers connected instance {} coordinator {} RenderPrep {} Rendering {} token {}",
                m_instance.value, m_endpoint.value, notice.first.value, notice.second.value, m_connection.value);
            return true;
        }
        case EExecutionEvent::stop:
        {
            m_closed = m_stopping = true;
            if ((notice.stop_reason == modules::EExecutionStop::execution_failure) ||
                (notice.stop_reason == modules::EExecutionStop::creation_failure))
            {
                m_failed = true;
            }
            return prepared() || m_failed;
        }
        default:
        {
            return child_notice(event, notice);
        }
    }
}

EExecutionStatus MV_STD_ABI_CALL CRenderingCoordinator::handle(void* const runtime, const modules::SInvocation* const invocation,
    modules::SExecutionProgress* const progress) noexcept
{
    if (!runtime || !invocation || !progress || (invocation->size != sizeof(*invocation)) || (invocation->version != 1u))
    {
        return EExecutionStatus::invalid_argument;
    }
    CRenderingCoordinator& self = *modules::TExecutionInstance<CRenderingCoordinator>::get(runtime);
    const bool failed_before = self.m_failed;
    if (!self.notify(invocation->event, invocation->notification)) self.m_failed = true;
    self.advance();
    *progress = {};
    progress->ready = self.m_connection.value && !self.m_closed && !self.m_failed;
    progress->work_complete = self.complete();
    if (self.m_preparation)
    {
        progress->preparation = self.m_preparation;
        progress->disposition = self.prepared() ? modules::EPreparationDisposition::complete : modules::EPreparationDisposition::pending;
    }
    if (self.m_failed && !failed_before)
    {
        MV_LOG_IMMEDIATE(error, "Rendering coordinator failure instance {} event {} correlation {}", self.m_instance.value,
            static_cast<unsigned>(invocation->event), invocation->notification.correlation);
        return EExecutionStatus::failed;
    }
    return EExecutionStatus::success;
}

EExecutionStatus MV_STD_ABI_CALL CRenderingCoordinator::destroy(void* const runtime) noexcept
{
    const CRenderingCoordinator* const self = modules::TExecutionInstance<CRenderingCoordinator>::get(runtime);
    if (!self || !self->complete())
    {
        return EExecutionStatus::failed;
    }
    modules::TExecutionInstance<CRenderingCoordinator>::destroy(runtime);
    return EExecutionStatus::success;
}

const modules::SExecutionV1& rendering_coordinator() noexcept
{
    static const modules::SExecutionV1 descriptor{ sizeof(modules::SExecutionV1), 1u, 0u,
        &CRenderingCoordinator::create, &CRenderingCoordinator::handle, &CRenderingCoordinator::destroy };
    return descriptor;
}

}   //  namespace rendering
