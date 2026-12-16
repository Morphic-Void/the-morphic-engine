
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    ordered_shutdown.hpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    30 Nov 26
//
//  Public child lifecycle checks for coordinator-owned shutdown ordering.

#pragma once

#include "framework/module/module_execution.hpp"
#include "platform/threading/native_thread_id.hpp"
#include "debug/macros.hpp"
#include <atomic>

namespace pump_tests
{

class COrderedShutdown
{
public:
    explicit COrderedShutdown(const modules::CCommunication& communication) noexcept
        : m_communication{ communication }
    {
        for (unsigned index = 0u; index < 2u; ++index)
        {
            m_children[index].owner = this;
            m_children[index].index = index;
        }
    }
    bool ready() const noexcept { return m_children[0].ready && m_children[1].ready; }
    bool complete() const noexcept
    {
        return m_children[0].retired && m_children[1].retired &&
            m_children[0].stop_result && m_children[1].stop_result && !m_bad_order.load(std::memory_order_acquire);
    }
    bool notice(const modules::SInvocation& invocation) noexcept
    {
        const modules::SExecutionNotification& notice = invocation.notification;
        for (unsigned index = 0u; index < 2u; ++index)
        {
            SChild& child = m_children[index];
            const std::int32_t correlation = static_cast<std::int32_t>(index) +
                ((invocation.event == modules::EExecutionEvent::child_stop_result) ? 82 : 80);
            if (notice.correlation != correlation) continue;
            if (!child.requested || (notice.status != services::EServiceStatus::success))
            {
                return false;
            }
            if (invocation.event == modules::EExecutionEvent::child_created)
            {
                if (child.created || !notice.first.value)
                {
                    return false;
                }
                child.created = true;
                child.endpoint = notice.first;
                return true;
            }
            if (!child.created || (notice.first.value != child.endpoint.value))
            {
                return false;
            }
            switch (invocation.event)
            {
                case modules::EExecutionEvent::child_ready:
                {
                    if (child.ready || child.ended)
                    {
                        return false;
                    }
                    child.ready = true;
                    if (ready()) MV_LOG(info, "Ordered shutdown: both children ready");
                    return true;
                }
                case modules::EExecutionEvent::child_ended:
                {
                    if (!child.ready || !child.stop_sent || child.ended)
                    {
                        return false;
                    }
                    child.ended = true;
                    return true;
                }
                case modules::EExecutionEvent::child_retired:
                {
                    // Native destruction records are read only after Host join.
                    if (!child.ended || child.retired || (child.destroyed != 1u) ||
                        (child.creations != 1u) || (child.started != 1u) || (child.stops != 1u) ||
                        (child.created_on != child.destroyed_on) ||
                        (child.created_on == platform::threading::query_current_thread_id()))
                    {
                        return false;
                    }
                    child.retired = true;
                    if (index == 0u) m_first_retired.store(true, std::memory_order_release);
                    MV_LOG(info, "Ordered shutdown: child {} retired with affine destruction", index);
                    return true;
                }
                case modules::EExecutionEvent::child_stop_result:
                {
                    if (!child.stop_sent || child.stop_result)
                    {
                        return false;
                    }
                    child.stop_result = true;
                    return true;
                }
                default:
                {
                    return false;
                }
            }
        }
        return false;
    }
    bool advance(const bool stopping, bool& runnable) noexcept
    {
        static const modules::SExecutionV1 descriptor{ sizeof(modules::SExecutionV1), 1u, 0u,
            &create, &handle, &destroy };
        static constexpr thread_ids::id_type threads[]{ thread_ids::rendering, thread_ids::audio };
        for (unsigned index = 0u; index < 2u; ++index)
        {
            SChild& child = m_children[index];
            if (!stopping && !child.requested)
            {
                modules::SExecutionIntent request;
                request.kind = modules::SExecutionIntent::EKind::create_child;
                request.correlation = 80 + static_cast<std::int32_t>(index);
                request.child = { &descriptor, &child, threads[index] };
                const modules::ESubmission result = m_communication.submit(request);
                if (result == modules::ESubmission::busy)
                {
                    runnable = true;
                    return true;
                }
                if (!modules::accepted(result)) return false;
                child.requested = true;
            }
            if (!stopping || !child.created || child.stop_sent ||
                ((index == 1u) && !m_children[0].retired))
            {
                continue;
            }
            modules::SExecutionIntent request;
            request.kind = modules::SExecutionIntent::EKind::stop_child;
            request.correlation = 82 + static_cast<std::int32_t>(index);
            request.endpoint = child.endpoint;
            child.permitted.store(true, std::memory_order_release);
            const modules::ESubmission result = m_communication.submit(request);
            if (!modules::accepted(result))
            {
                child.permitted.store(false, std::memory_order_release);
                if (result != modules::ESubmission::busy) return false;
                runnable = true;
                return true;
            }
            child.stop_sent = true;
        }
        return !m_bad_order.load(std::memory_order_acquire);
    }

private:
    struct SChild
    {
        COrderedShutdown* owner{};
        unsigned index{};
        services::SClientToken endpoint;
        std::atomic<bool> permitted{ false };
        // Only the child's native callbacks access these until retirement.
        platform::threading::CPlatformThreadId created_on, destroyed_on;
        unsigned creations{}, started{}, stops{}, destroyed{};
        bool stopping{};
        // Coordinator-owned lifecycle observations.
        bool requested{}, created{}, ready{}, ended{}, retired{}, stop_sent{}, stop_result{};
    };
    const modules::CCommunication& m_communication;
    SChild m_children[2];
    std::atomic<bool> m_first_retired{ false }, m_bad_order{ false };

    static modules::EExecutionStatus MV_STD_ABI_CALL create(const modules::SExecutionContext* const context,
        void** const runtime) noexcept
    {
        if (!context || !runtime || !context->creation_context)
        {
            return modules::EExecutionStatus::invalid_argument;
        }
        SChild& child = *static_cast<SChild*>(context->creation_context);
        ++child.creations;
        child.created_on = platform::threading::query_current_thread_id();
        *runtime = &child;
        return modules::EExecutionStatus::success;
    }
    static modules::EExecutionStatus MV_STD_ABI_CALL handle(void* const runtime,
        const modules::SInvocation* const invocation, modules::SExecutionProgress* const progress) noexcept
    {
        if (!runtime || !modules::valid_execution_call(invocation, progress))
        {
            return modules::EExecutionStatus::invalid_argument;
        }
        SChild& child = *static_cast<SChild*>(runtime);
        if (invocation->event == modules::EExecutionEvent::start) ++child.started;
        if (invocation->event == modules::EExecutionEvent::stop)
        {
            ++child.stops;
            child.stopping = true;
            if (!child.permitted.load(std::memory_order_acquire) ||
                ((child.index == 1u) && !child.owner->m_first_retired.load(std::memory_order_acquire)))
            {
                child.owner->m_bad_order.store(true, std::memory_order_release);
                MV_LOG_IMMEDIATE(error, "Ordered shutdown: child {} stopped before coordinator permission", child.index);
            }
            MV_LOG(info, "Ordered shutdown: child {} cleanup completed", child.index);
        }
        *progress = {};
        progress->ready = true;
        progress->work_complete = child.stopping;
        return modules::EExecutionStatus::success;
    }
    static modules::EExecutionStatus MV_STD_ABI_CALL destroy(void* const runtime) noexcept
    {
        SChild& child = *static_cast<SChild*>(runtime);
        child.destroyed_on = platform::threading::query_current_thread_id();
        ++child.destroyed;
        return (child.stopping && (child.created_on == child.destroyed_on) && (child.destroyed == 1u)) ?
            modules::EExecutionStatus::success : modules::EExecutionStatus::failed;
    }
};

}   // namespace pump_tests
