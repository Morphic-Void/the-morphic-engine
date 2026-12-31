
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    audio_execution.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    31 Oct 26
//
//  The service owns all device operations; idle loading never opens a device.

#include "framework/system/system_ids.hpp"
#include "framework/communications/module_tests.hpp"
#include "framework/module/module_messages.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include "audio/runtime/audio_execution.hpp"
#if MV_PLATFORM_WINDOWS
#include "wasapi_output.hpp"
#elif MV_PLATFORM_LINUX
#include "alsa_output.hpp"
#include "pulse_output.hpp"
#include <cstdlib>
#else
#error "Audio requires a native output for this target."
#endif
#include "framework/module/module_binding_context.hpp"
#include "framework/module/TExecutionInstance.hpp"

namespace audio
{

CAudioExecution::CAudioExecution(const modules::SExecutionContext& context, IAudioOutput& output,
    const SRunClock clock) noexcept
    : m_communication{ *context.communication }, m_run{ output, clock }
{
}

bool CAudioExecution::complete() const noexcept
{
    return m_stopping && !m_run.active() && !m_pending && !m_rejected;
}

static modules::RunTestsResult report(const modules::ETestRunStatus status) noexcept
{
    modules::RunTestsResult result{ module_ids::audio, status };
    if (status == modules::ETestRunStatus::success)
    {
        result.passed = 1u;
    }
    else if ((status == modules::ETestRunStatus::unavailable) || (status == modules::ETestRunStatus::cancelled))
    {
        result.skipped = 1u;
    }
    else if (status == modules::ETestRunStatus::failed)
    {
        result.failed = 1u;
    }
    return result;
}

bool CAudioExecution::reply(const connections::SToken token, const threading::CErasedPodMsg& message) noexcept
{
    const modules::ESubmission result = m_communication.submit({ modules::SDestination::EKind::connection, {}, token }, message);
    if (result == modules::ESubmission::busy) return false;
    if ((result == modules::ESubmission::invalid) || (result == modules::ESubmission::transport_failed) ||
        (result == modules::ESubmission::published_wake_failed)) m_failed = true;
    //  A closed conversation explicitly cancels its outstanding data reply.
    return true;
}

void CAudioExecution::service() noexcept
{
    if (!m_enabled && !m_work_closed && !m_stopping)
    {
        modules::SExecutionIntent intent;
        intent.kind = modules::SExecutionIntent::EKind::participate;
        intent.correlation = 0;
        const modules::ESubmission result = m_communication.submit(intent);
        m_enabled = modules::accepted(result);
        if (!m_enabled && (result != modules::ESubmission::busy)) m_failed = true;
        if (m_enabled) MV_LOG(info, "Audio: Running (device closed)");
    }
    if (m_stopping || m_failed || (m_pending &&
        !m_communication.query({ modules::SDestination::EKind::connection, {}, m_conversation }).active))
    {
        m_run.cancel();
        m_pending = false;
    }
    else m_run.check();
    if (m_pending && !m_run.active())
    {
        const modules::ETestRunStatus status = m_run.result();
        if (!m_reported) MV_LOG(info, "Audio: Test complete after cleanup (status {})", static_cast<unsigned>(status));
        m_reported = true;
        if (reply(m_conversation, threading::make_pod_message(m_correlation, report(status)))) m_pending = false;
    }
    if (m_rejected && reply(m_rejected_connection, m_rejected_reply)) m_rejected = false;
}

void CAudioExecution::receive(const threading::CErasedPodMsg& message, const connections::SSource& source) noexcept
{
    using modules::EAudioOperation;
    using modules::ETestRunStatus;
    const connections::SToken token = source.connection;
    const std::int32_t slot = message.query_async_slot();
    modules::SAudioGenerator request;
    if ((source.kind != connections::SSource::EKind::direct) || (source.address != system_ids::executive) ||
        !token.value || (slot < 0) || !message.copy_payload_to(request) || m_rejected ||
        (m_owner.value && (m_owner.value != token.value)))
    {
        m_failed = true;
        return;
    }
    const bool closed = m_work_closed || m_stopping || m_failed ||
        !m_communication.query({ modules::SDestination::EKind::connection, {}, token }).active;
    if (request.operation == EAudioOperation::update)
    {
        if (request.compatible() && !closed && m_pending && m_run.active() && (slot == m_correlation))
        {
            m_run.update(request.parameter);
        }
        return;
    }
    //  A duplicate request must never manufacture a terminal result for
    //  an outstanding loan. A new residence gets a fresh connection.
    if (slot <= m_last_slot)
    {
        m_failed = true;
        return;
    }
    m_owner = token;
    m_last_slot = slot;
    ETestRunStatus status = ETestRunStatus::invalid_request;
    std::int32_t reply_slot = slot;
    if (closed) status = ETestRunStatus::cancelled;
    else if (request.compatible() && request.state && request.fill)
    {
        if (request.operation == EAudioOperation::install)
        {
            if (!m_pending)
            {
                m_correlation = slot;
                m_conversation = token;
                m_pending = true;
                m_reported = false;
                m_run.begin(request);
                return;
            }
            status = ETestRunStatus::busy;
        }
        else if ((request.operation == EAudioOperation::replace) && m_pending &&
            (request.previous == m_correlation) && m_run.replace(request))
        {
            reply_slot = m_correlation;
            m_correlation = slot;
            status = ETestRunStatus::cancelled;
        }
    }
    m_rejected_connection = token;
    m_rejected_reply = threading::make_pod_message(reply_slot, report(status));
    m_rejected = true;
}

modules::EExecutionStatus CAudioExecution::handle(const modules::SInvocation& invocation, modules::SExecutionProgress& progress) noexcept
{
    const bool failed_before = m_failed;
    switch (invocation.event)
    {
        case modules::EExecutionEvent::start:
        case modules::EExecutionEvent::service_async:
        {
            service();
            break;
        }
        case modules::EExecutionEvent::admission_closed:
        {
            m_work_closed = true;
            m_run.cancel();
            service();
            break;
        }
        case modules::EExecutionEvent::prepare_shutdown:
        {
            m_preparation = invocation.notification.preparation;
            break;
        }
        case modules::EExecutionEvent::stop:
        {
            m_stopping = true;
            m_run.cancel();
            m_pending = m_rejected = false;
            MV_LOG(info, "Audio: Exited");
            break;
        }
        case modules::EExecutionEvent::participation:
        {
            if (invocation.notification.connection_status != connections::EStatus::success) m_failed = true;
            break;
        }
        case modules::EExecutionEvent::connection_offered:
        {
            modules::SExecutionIntent intent;
            intent.kind = modules::SExecutionIntent::EKind::consent;
            intent.connection = invocation.notification.connection;
            intent.decision = (!m_work_closed && !invocation.notification.bulk.is_bulk() && (invocation.notification.peer == system_ids::executive)) ?
                connections::EStatus::success : connections::EStatus::rejected;
            if (!modules::accepted(m_communication.submit(intent))) m_failed = true;
            break;
        }
        case modules::EExecutionEvent::connection_closing:
        {
            const connections::SToken token = invocation.notification.connection;
            if (m_pending && (m_conversation.value == token.value))
            {
                m_run.cancel();
                m_pending = false;
            }
            if (m_rejected && (m_rejected_connection.value == token.value)) m_rejected = false;
            modules::SExecutionIntent intent;
            intent.kind = modules::SExecutionIntent::EKind::connection_quiescent;
            intent.connection = token;
            if (!modules::accepted(m_communication.submit(intent))) m_failed = true;
            break;
        }
        case modules::EExecutionEvent::connection_retired:
        {
            if (m_owner.value == invocation.notification.connection.value)
            {
                m_owner = {};
                m_last_slot = -1;
            }
            break;
        }
        case modules::EExecutionEvent::message:
        {
            if (!invocation.message) m_failed = true;
            else receive(*invocation.message, invocation.source);
            break;
        }
        default:
        {
            break;
        }
    }
    progress = {};
    if (m_preparation)
    {
        progress.preparation = m_preparation;
        const bool settled = !m_run.active() && !m_pending && !m_rejected;
        progress.disposition = settled ? modules::EPreparationDisposition::complete : modules::EPreparationDisposition::pending;
    }
    progress.ready = m_enabled ? 1u : 0u;
    progress.direct_input = (!m_rejected && !m_stopping && !m_failed) ? 1u : 0u;
    progress.work_complete = complete() ? 1u : 0u;
    //  A refused direct reply waits for its capacity notification. Device work
    //  keeps the run's existing nearest deadline, including continuous ingress.
    if (!m_run.remaining_wait(progress.next_wake_ns)) progress.next_wake_ns = 0u;
    return (m_failed && !failed_before) ? modules::EExecutionStatus::failed : modules::EExecutionStatus::success;
}

class CNativeAudioExecution
{
public:
    CNativeAudioExecution(const modules::SExecutionContext& context, memory::CMemoryContext& memory) noexcept;

    static modules::EExecutionStatus MV_STD_ABI_CALL create(const modules::SExecutionContext* const context, void** const runtime) noexcept;
    static modules::EExecutionStatus MV_STD_ABI_CALL handle(void* const runtime, const modules::SInvocation* const invocation, modules::SExecutionProgress* const progress) noexcept;
    static modules::EExecutionStatus MV_STD_ABI_CALL destroy(void* const runtime) noexcept;
    static modules::EIdleResult MV_STD_ABI_CALL wait(void* const runtime, const std::uint64_t latest_awake_ns,
        platform::threading::SOwnerWaitDiagnostic* const diagnostic) noexcept;

private:
#if MV_PLATFORM_WINDOWS
    CWasapiOutput m_output;
#elif MV_PLATFORM_LINUX
    CAlsaOutput m_alsa;
    CPulseOutput m_output;
#endif
    CAudioExecution m_execution;
};

#if MV_PLATFORM_LINUX
CNativeAudioExecution::CNativeAudioExecution(const modules::SExecutionContext& context, memory::CMemoryContext& memory) noexcept
    : m_alsa{ context.engine_wake, memory, std::getenv("MORPHIC_AUDIO_ALSA_PCM") }, m_output{ context.engine_wake },
      m_execution{ context, (m_alsa.selected() ? static_cast<IAudioOutput&>(m_alsa) : m_output) }
{
}
#elif MV_PLATFORM_WINDOWS
CNativeAudioExecution::CNativeAudioExecution(const modules::SExecutionContext& context, memory::CMemoryContext&) noexcept
    : m_output{ context.engine_wake }, m_execution{ context, m_output }
{
}
#endif

modules::EIdleResult MV_STD_ABI_CALL CNativeAudioExecution::wait(void* const runtime, const std::uint64_t latest_awake_ns,
    platform::threading::SOwnerWaitDiagnostic* const diagnostic) noexcept
{
    if (!runtime || !diagnostic)
    {
        return modules::EIdleResult::failed;
    }
    CNativeAudioExecution* const self = modules::TExecutionInstance<CNativeAudioExecution>::get(runtime);
#if MV_PLATFORM_LINUX
    if (self->m_alsa.selected())
    {
        return self->m_alsa.wait(latest_awake_ns, *diagnostic);
    }
#endif
    return self->m_output.wait(latest_awake_ns, *diagnostic);
}

modules::EExecutionStatus MV_STD_ABI_CALL CNativeAudioExecution::create(const modules::SExecutionContext* const context, void** const runtime) noexcept
{
    if (!context || !runtime || (context->size != sizeof(*context)) || (context->version != 1u) ||
        !context->communication || !modules::is_thread_context_ready(context))
    {
        return modules::EExecutionStatus::invalid_argument;
    }
    *runtime = nullptr;
    if (!context->engine_wake.valid())
    {
        return modules::EExecutionStatus::invalid_argument;
    }
    memory::CMemoryContext* const memory = memory::get_ambient_memory_context();
    if (!memory)
    {
        return modules::EExecutionStatus::failed;
    }
    *runtime = modules::TExecutionInstance<CNativeAudioExecution>::create_in(*memory, *context, *memory);
    return (*runtime != nullptr) ? modules::EExecutionStatus::success : modules::EExecutionStatus::failed;
}

modules::EExecutionStatus MV_STD_ABI_CALL CNativeAudioExecution::handle(void* const runtime, const modules::SInvocation* const invocation, modules::SExecutionProgress* const progress) noexcept
{
    if (!runtime || !modules::valid_execution_call(invocation, progress))
    {
        return modules::EExecutionStatus::invalid_argument;
    }
    return modules::TExecutionInstance<CNativeAudioExecution>::get(runtime)->m_execution.handle(*invocation, *progress);
}

modules::EExecutionStatus MV_STD_ABI_CALL CNativeAudioExecution::destroy(void* const runtime) noexcept
{
    CNativeAudioExecution* const self = modules::TExecutionInstance<CNativeAudioExecution>::get(runtime);
    if (!self || !self->m_execution.complete())
    {
        return modules::EExecutionStatus::failed;
    }
    modules::TExecutionInstance<CNativeAudioExecution>::destroy(runtime);
    return modules::EExecutionStatus::success;
}

modules::SExecutionV1 audio_execution() noexcept
{
    modules::SExecutionV1 execution;
    execution.create = &CNativeAudioExecution::create;
    execution.handle = &CNativeAudioExecution::handle;
    execution.destroy = &CNativeAudioExecution::destroy;
    execution.wait = &CNativeAudioExecution::wait;
    return execution;
}

}   //  namespace audio
