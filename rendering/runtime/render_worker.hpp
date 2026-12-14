
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    render_worker.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    05 Dec 26
//
//  Common serviced-worker participation, exact peer routing and cooperative preparation.

#pragma once

#include "runtime/rendering_execution.hpp"
#include "runtime/worker_link.hpp"
#include "runtime/platform_dependency.hpp"
#include "rendering/module/types/local_types.hpp"
#include "framework/module/TExecutionInstance.hpp"
#include "framework/module/module_binding_context.hpp"
#include "debug/macros.hpp"
#include "platform/threading/native_thread_id.hpp"

namespace rendering
{

static_assert(sizeof(RequestsClosed) == 1u);
static_assert(threading::CErasedPodMsg::is_payload_compatible_with<RequestsClosed>());

// Execution-side external services. Its sibling protocol owns the native context.
struct SRenderingWork
{
    static constexpr thread_ids::id_type k_thread = thread_ids::rendering;
    explicit SRenderingWork(const modules::SExecutionContext&) noexcept {}
    bool start() noexcept { return true; }
    void close() noexcept {}
    bool service(bool&) noexcept { return true; }
    bool pending() const noexcept { return false; }
    bool host(const threading::CErasedPodMsg&) noexcept { return false; }
    bool external(const connections::SToken, const threading::CErasedPodMsg&) noexcept { return false; }
};

struct SNoPeerWork : SPodPeerLifetime
{
    explicit SNoPeerWork(const modules::SExecutionContext&) noexcept {}
    void close() noexcept {}
    void lost(const SWorkerLink&) noexcept {}
    bool pending() const noexcept { return false; }
    bool receive(const threading::CErasedPodMsg&, const bool) noexcept { return false; }
    bool service(const modules::CCommunication&, const connections::SToken, const bool, CPlatformDependency&) noexcept { return true; }
};

template<typename Domain, typename PeerWork = SNoPeerWork>
class TRenderWorker final
{
public:
    explicit TRenderWorker(const modules::SExecutionContext& context) noexcept
        : m_configuration{ *static_cast<const SWorkerConfiguration*>(context.creation_context) },
          m_endpoint{ context.endpoint }, m_communication{ *context.communication }, m_domain{ context }, m_work{ context }
    {
        m_work.bind(m_domain);
    }

    static modules::EExecutionStatus MV_STD_ABI_CALL create(const modules::SExecutionContext* const context, void** const output) noexcept
    {
        if (!context || !output || (context->size != sizeof(*context)) || (context->version != 1u) ||
            !context->communication || !context->instance.value || !context->endpoint.value || !context->creation_context ||
            !modules::is_thread_context_ready(context))
        {
            return modules::EExecutionStatus::invalid_argument;
        }
        const auto& configuration = *static_cast<const SWorkerConfiguration*>(context->creation_context);
        const bool prep = configuration.thread == thread_ids::render_prep;
        if ((configuration.instance.value != context->instance.value) || (!prep && (configuration.thread != thread_ids::rendering)) ||
            (context->address != system_ids::ops::make_system_id(module_ids::rendering, configuration.thread)) || (prep && !context->batch) ||
            (configuration.thread != Domain::k_thread))
        {
            return modules::EExecutionStatus::invalid_argument;
        }
        *output = modules::TExecutionInstance<TRenderWorker>::create(*context);
        return *output ? modules::EExecutionStatus::success : modules::EExecutionStatus::failed;
    }
    static modules::EExecutionStatus MV_STD_ABI_CALL handle(void* const runtime, const modules::SInvocation* const invocation,
        modules::SExecutionProgress* const progress) noexcept
    {
        if (!runtime || !invocation || !progress || (invocation->size != sizeof(*invocation)) || (invocation->version != 1u))
        {
            return modules::EExecutionStatus::invalid_argument;
        }
        return modules::TExecutionInstance<TRenderWorker>::get(runtime)->dispatch(*invocation, *progress);
    }
    static modules::EExecutionStatus MV_STD_ABI_CALL destroy(void* const runtime) noexcept
    {
        const TRenderWorker* const self = modules::TExecutionInstance<TRenderWorker>::get(runtime);
        if (!self || !self->m_stopping || !self->settled())
        {
            return modules::EExecutionStatus::failed;
        }
        MV_LOG(info, "Rendering worker destroyed instance {} endpoint {} native {} outstanding 0", self->m_configuration.instance.value,
            self->m_endpoint.value, platform::threading::query_current_thread_id().value());
        modules::TExecutionInstance<TRenderWorker>::destroy(runtime);
        return modules::EExecutionStatus::success;
    }
    static const modules::SExecutionV1& descriptor() noexcept
    {
        static const modules::SExecutionV1 value{ sizeof(modules::SExecutionV1), 1u, 0u, &create, &handle, &destroy };
        return value;
    }

private:
    enum class EPhase { empty, consent, offered, active, closing, quiescent };

    struct SLink
    {
        connections::SToken token;
        services::SClientToken endpoint;
        system_ids::id_type address{};
        EPhase phase{};
        bool authorised{}, sibling{};
    };

    SLink* find(const connections::SToken token) noexcept
    {
        if (!token.value) return nullptr;
        for (SLink& link : m_links)
        {
            if (link.token.value == token.value)
            {
                return &link;
            }
        }
        return nullptr;
    }
    static bool accepts_configuration(const bool sibling, const modules::SExecutionNotification& notice) noexcept
    {
        const connections::EPodAdmission mode = sibling ? connections::EPodAdmission::same_module_structural :
            connections::EPodAdmission::registered_system;
        return (notice.pod_admission == mode) && (notice.connection_version == 1u) &&
            !notice.bulk.is_bulk() && (notice.bulk.producer == module_ids::id_type{});
    }
    bool offer(const modules::SExecutionNotification& notice) noexcept
    {
        if (!notice.connection.value || find(notice.connection))
        {
            return false;
        }
        const bool prep = m_configuration.thread == thread_ids::render_prep;
        const thread_ids::id_type other = prep ? thread_ids::rendering : thread_ids::render_prep;
        const bool sibling = notice.peer == system_ids::ops::make_system_id(module_ids::rendering, other);
        const bool external = prep && (notice.peer == system_ids::executive);
        bool authorised = m_participated && !m_closed && accepts_configuration(sibling, notice) &&
            notice.first.value && (notice.first.value != m_endpoint.value) &&
            ((sibling && !m_peer.value) || (external && m_peer_active));
        SLink* vacant = nullptr;
        for (SLink& link : m_links)
        {
            if (link.authorised && (link.address == notice.peer)) authorised = false;
            if (!vacant && !link.token.value) vacant = &link;
        }
        if (!vacant) return false;
        *vacant = { notice.connection, notice.first, notice.peer, EPhase::consent, authorised, sibling };
        if (authorised && sibling) m_peer = notice.connection;
        return true;
    }
    void close() noexcept
    {
        if (m_closed) return;
        m_closed = true;
        m_work.close();
        m_domain.close();
        m_platform.close();
    }
    bool settled() const noexcept
    {
        const bool peer_settled = !m_peer.value || m_link_lost || (m_peer_active && m_sent_marker && m_received_marker);
        return peer_settled && (!m_participation_sent || m_participation_result) &&
            !m_work.pending() && !m_platform.pending() && !m_domain.pending();
    }
    bool link_event(const modules::EExecutionEvent event, const modules::SExecutionNotification& notice) noexcept
    {
        SLink* const link = find(notice.connection);
        if (!link && (event == modules::EExecutionEvent::connection_closing))
        {
            // Host may cancel an offer before dispatching it to the worker.
            for (SLink& unused : m_links)
            {
                if (unused.token.value) continue;
                if (!notice.connection.value) return false;
                unused = { notice.connection, notice.first, notice.peer, EPhase::closing };
                return true;
            }
        }
        if (!link || (notice.peer != link->address) || (notice.first.value != link->endpoint.value))
        {
            return false;
        }
        if (event == modules::EExecutionEvent::connection_available)
        {
            if (!link->authorised || (link->phase != EPhase::offered) || !accepts_configuration(link->sibling, notice))
            {
                return false;
            }
            link->phase = EPhase::active;
            if (link->sibling)
            {
                m_peer_active = true;
                m_work.activate({ link->token, m_endpoint, link->endpoint });
            }
            MV_LOG(info, "Rendering worker active instance {} endpoint {} peer {} token {} POD admission {}",
                m_configuration.instance.value, m_endpoint.value, link->endpoint.value, link->token.value,
                static_cast<unsigned>(notice.pod_admission));
            return true;
        }
        if (event == modules::EExecutionEvent::connection_retired)
        {
            if (link->phase != EPhase::quiescent)
            {
                return false;
            }
            if (link->sibling && link->authorised)
            {
                if (!m_work.retired({ link->token, m_endpoint, link->endpoint }))
                {
                    return false;
                }
                m_peer = {};
            }
            *link = {};
            return true;
        }
        const bool loss = link->authorised && link->sibling;
        const bool orderly = (m_sent_marker && m_received_marker && !m_work.pending()) ||
            (m_closed && !m_peer_active && ((link->phase == EPhase::consent) || (link->phase == EPhase::offered)));
        link->phase = EPhase::closing;
        if (loss)
        {
            m_work.lost({ link->token, m_endpoint, link->endpoint });
            m_peer_active = false;
            m_link_lost = true;
            close();
        }
        return !loss || orderly || m_stopping;
    }
    bool message(const modules::SInvocation& invocation) noexcept
    {
        if (!invocation.message) return false;
        const threading::CErasedPodMsg& pod = *invocation.message;
        if (invocation.source.is_host())
        {
            if ((invocation.source.address != system_ids::host) || invocation.source.endpoint.value || invocation.source.connection.value)
            {
                return false;
            }
            bool handled{};
            if (!m_work.host(pod, handled)) return false;
            if (handled) return true;
            return pod.is_payload_a<modules::ModuleResult>() ? m_platform.consume(pod) : m_domain.host(pod);
        }
        SLink* const link = find(invocation.source.connection);
        if ((invocation.source.kind != connections::SSource::EKind::direct) || !link || !link->authorised ||
            (link->phase != EPhase::active) || (invocation.source.address != link->address) ||
            (invocation.source.endpoint.value != link->endpoint.value))
        {
            return false;
        }
        if (!link->sibling)
        {
            bool handled{};
            if (!m_work.handle_external(link->token, pod, handled)) return false;
            if (handled) return true;
            return m_domain.external(link->token, pod);
        }
        if (pod.is_payload_a<RequestsClosed>())
        {
            if (m_received_marker || (pod.query_async_slot() != -1))
            {
                return false;
            }
            m_received_marker = true;
            MV_LOG(info, "Rendering worker consumed RequestsClosed endpoint {} token {}", m_endpoint.value, m_peer.value);
            close();
            return true;
        }
        return m_work.receive(pod, m_received_marker);
    }
    bool notify(const modules::SInvocation& invocation) noexcept
    {
        using modules::EExecutionEvent;
        const modules::SExecutionNotification& notice = invocation.notification;
        switch (invocation.event)
        {
            case EExecutionEvent::start:
            {
                MV_LOG(info, "Rendering worker started instance {} endpoint {} native {}", m_configuration.instance.value,
                    m_endpoint.value, platform::threading::query_current_thread_id().value());
                return m_domain.start();
            }
            case EExecutionEvent::provider_admission_closed:
            case EExecutionEvent::service_async:
            {
                return true;
            }
            case EExecutionEvent::participation:
            {
                if (!m_participation_sent || m_participation_result || (notice.correlation != 0))
                {
                    return false;
                }
                m_participation_result = true;
                m_participated = notice.connection_status == connections::EStatus::success;
                MV_LOG(info, "Rendering worker participation instance {} endpoint {} status {}", m_configuration.instance.value,
                    m_endpoint.value, static_cast<unsigned>(notice.connection_status));
                return m_participated || (m_closed && (notice.connection_status == connections::EStatus::closing));
            }
            case EExecutionEvent::connection_offered:
            {
                return offer(notice);
            }
            case EExecutionEvent::connection_available:
            case EExecutionEvent::connection_closing:
            case EExecutionEvent::connection_retired:
            {
                return link_event(invocation.event, notice);
            }
            case EExecutionEvent::admission_closed:
            {
                close();
                return true;
            }
            case EExecutionEvent::prepare_shutdown:
            {
                if (m_preparation || !notice.preparation || (notice.first.value != m_endpoint.value) ||
                    (notice.instance.value != m_configuration.instance.value))
                {
                    return false;
                }
                m_preparation = notice.preparation;
                close();
                return true;
            }
            case EExecutionEvent::stop:
            {
                close();
                m_stopping = true;
                MV_LOG(info, "Rendering worker stop endpoint {} token {} preparation {}", m_endpoint.value, m_peer.value, m_preparation);
                return true;
            }
            case EExecutionEvent::dependency_unavailable:
            {
                m_platform.unavailable(notice);
                return true;
            }
            case EExecutionEvent::message:
            {
                return message(invocation);
            }
            default:
            {
                return false;
            }
        }
    }
    bool service(bool& continuation) noexcept
    {
        using modules::ESubmission;
        using Kind = modules::SExecutionIntent::EKind;
        if (!m_closed && !m_participation_sent)
        {
            modules::SExecutionIntent intent;
            intent.kind = Kind::participate;
            intent.correlation = 0;
            const ESubmission status = m_communication.submit(intent);
            m_participation_sent = modules::accepted(status);
            if (status == ESubmission::closed) close();
            else if ((status != ESubmission::accepted) && (status != ESubmission::busy))
            {
                return false;
            }
        }
        // A final resource or test completion can make an external link quiescent on this turn.
        const bool domain_ok = m_domain.service(continuation);
        const bool local_ok = m_work.service_local(continuation);
        for (SLink& link : m_links)
        {
            modules::SExecutionIntent intent;
            intent.connection = link.token;
            if (link.phase == EPhase::consent)
            {
                intent.kind = Kind::consent;
                intent.decision = link.authorised ? connections::EStatus::success : connections::EStatus::rejected;
            }
            else if ((link.phase == EPhase::closing) && (link.sibling ?
                (!link.authorised || m_work.local_quiescent({ link.token, m_endpoint, link.endpoint })) :
                (!m_domain.pending() && !m_work.external_pending(link.token))))
            {
                intent.kind = Kind::connection_quiescent;
            }
            else continue;
            const ESubmission status = m_communication.submit(intent);
            if (status == ESubmission::busy) continue;
            if (modules::accepted(status)) link.phase = (intent.kind == Kind::consent) ? EPhase::offered : EPhase::quiescent;
            if (status != ESubmission::accepted)
            {
                return false;
            }
        }
        if (m_peer_active && !m_stopping)
        {
            if (!m_work.service(m_communication, m_peer, m_closed, m_platform))
            {
                return false;
            }
            if (m_closed && !m_sent_marker)
            {
                const ESubmission status = m_communication.submit({ modules::SDestination::EKind::connection, {}, m_peer },
                    threading::make_pod_message(-1, RequestsClosed{}));
                if ((status == ESubmission::busy) && !m_marker_busy)
                {
                    m_marker_busy = true;
                    MV_LOG(info, "Rendering worker waiting for marker capacity endpoint {} token {}", m_endpoint.value, m_peer.value);
                }
                m_sent_marker = modules::accepted(status);
                if (m_sent_marker)
                {
                    MV_LOG(info, "Rendering worker published RequestsClosed endpoint {} token {}", m_endpoint.value, m_peer.value);
                }
                if ((status != ESubmission::accepted) && (status != ESubmission::busy))
                {
                    return false;
                }
            }
        }
        const bool dependency_ok = m_platform.progress(m_communication);
        return domain_ok && local_ok && dependency_ok;
    }

public:
    PeerWork& peer_work() noexcept { return m_work; }

    modules::EExecutionStatus dispatch(const modules::SInvocation& invocation, modules::SExecutionProgress& progress) noexcept
    {
        m_work.invocation_budget(invocation.time_budget_ns);
        const bool failed_before = m_failed;
        if (!notify(invocation)) m_failed = true;
        if (m_failed) close();
        bool continuation = false;
        if (!service(continuation))
        {
            m_failed = true;
            close();
        }
        progress = {};
        progress.ready = m_participated && !m_closed && !m_failed;
        progress.work_pending = continuation;
        progress.next_wake_ns = m_work.next_wake();
        progress.work_complete = m_stopping && settled();
        if (m_preparation)
        {
            progress.preparation = m_preparation;
            const bool complete = settled();
            progress.disposition = complete ? modules::EPreparationDisposition::complete : modules::EPreparationDisposition::pending;
            if (complete && !m_prepared)
            {
                m_prepared = true;
                MV_LOG(info, "Rendering worker locally prepared endpoint {} token {} preparation {} outstanding 0",
                    m_endpoint.value, m_peer.value, m_preparation);
            }
        }
        if (m_failed && !failed_before)
        {
            MV_LOG_IMMEDIATE(error, "Rendering worker failure instance {} endpoint {} token {} event {} slot {}",
                m_configuration.instance.value, m_endpoint.value, m_peer.value, static_cast<unsigned>(invocation.event),
                (invocation.message ? invocation.message->query_async_slot() : invocation.notification.correlation));
            return modules::EExecutionStatus::failed;
        }
        return modules::EExecutionStatus::success;
    }

private:
    const SWorkerConfiguration m_configuration;
    const services::SClientToken m_endpoint;
    const modules::CCommunication m_communication;
    Domain m_domain;
    PeerWork m_work;
    CPlatformDependency m_platform;
    SLink m_links[8];
    connections::SToken m_peer;
    std::uint64_t m_preparation{};
    bool m_participation_sent{}, m_participation_result{}, m_participated{};
    bool m_peer_active{}, m_link_lost{}, m_sent_marker{}, m_received_marker{};
    bool m_closed{}, m_stopping{}, m_failed{}, m_prepared{}, m_marker_busy{};
};

}   //  namespace rendering
