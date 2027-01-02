
//  Copyright (c) 2027 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    ai_execution.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    02 Jan 27
//
//  AI service lifetime on its dedicated Host-managed thread.

#include "runtime/ai_execution.hpp"
#include "framework/module/module_binding_context.hpp"
#include "framework/module/TExecutionInstance.hpp"
#include "debug/macros.hpp"
#include "system/system_context.hpp"

namespace ai
{

struct SService
{
    explicit SService(const modules::SExecutionContext& context) noexcept
        : instance{ context.instance }, endpoint{ context.endpoint } {}

    const modules::SModuleInstance instance;
    const services::SClientToken endpoint;
    bool ready{}, closed{}, stopping{};
};

static modules::EExecutionStatus MV_STD_ABI_CALL create(const modules::SExecutionContext* const context,
    void** const runtime) noexcept
{
    constexpr system_ids::id_type address = system_ids::ops::make_system_id(module_ids::ai, thread_ids::ai);
    if (!runtime || !context || (context->size != sizeof(*context)) || (context->version != 1u) ||
        !context->communication || !context->instance.value || !context->endpoint.value ||
        (context->address != address) || !modules::is_thread_context_ready(context) ||
        (system_context::get_ambient_system_id() != address))
    {
        return modules::EExecutionStatus::invalid_argument;
    }
    *runtime = modules::TExecutionInstance<SService>::create(*context);
    return *runtime ? modules::EExecutionStatus::success : modules::EExecutionStatus::failed;
}

static modules::EExecutionStatus MV_STD_ABI_CALL handle(void* const runtime,
    const modules::SInvocation* const invocation, modules::SExecutionProgress* const progress) noexcept
{
    if (!runtime || !modules::valid_execution_call(invocation, progress))
    {
        return modules::EExecutionStatus::invalid_argument;
    }
    SService& service = *modules::TExecutionInstance<SService>::get(runtime);
    switch (invocation->event)
    {
        case modules::EExecutionEvent::start:
        {
            if (!service.closed && !service.stopping)
            {
                service.ready = true;
                MV_LOG(info, "AI service ready instance {} endpoint {}", service.instance.value, service.endpoint.value);
            }
            break;
        }
        case modules::EExecutionEvent::admission_closed:
        {
            service.closed = true;
            MV_LOG(info, "AI admission closed instance {} endpoint {}", service.instance.value, service.endpoint.value);
            break;
        }
        case modules::EExecutionEvent::stop:
        {
            service.stopping = true;
            MV_LOG(info, "AI service stopped instance {} endpoint {}", service.instance.value, service.endpoint.value);
            break;
        }
        case modules::EExecutionEvent::prepare_shutdown:
        case modules::EExecutionEvent::membership_settled:
        case modules::EExecutionEvent::provider_admission_closed:
        case modules::EExecutionEvent::service_async:
        {
            break;
        }
        default:
        {
            return modules::EExecutionStatus::failed;
        }
    }
    //  No domain work or deadlines. The serviced preamble parks on the engine wake.
    *progress = {};
    progress->ready = service.ready;
    progress->direct_input = 0u;
    progress->work_complete = service.stopping;
    return modules::EExecutionStatus::success;
}

static modules::EExecutionStatus MV_STD_ABI_CALL destroy(void* const runtime) noexcept
{
    const SService* const service = modules::TExecutionInstance<SService>::get(runtime);
    if (!service || !service->stopping)
    {
        return modules::EExecutionStatus::failed;
    }
    modules::TExecutionInstance<SService>::destroy(runtime);
    return modules::EExecutionStatus::success;
}

modules::SExecutionV1 ai_execution() noexcept
{
    modules::SExecutionV1 execution;
    execution.create = &create;
    execution.handle = &handle;
    execution.destroy = &destroy;
    return execution;
}

}   //  namespace ai
