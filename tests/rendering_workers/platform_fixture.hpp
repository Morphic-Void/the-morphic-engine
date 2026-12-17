
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    platform_fixture.hpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    05 Dec 26
//
//  Pumped test provider for worker first-use Platform acquisition and retirement.

#pragma once

#include "framework/module/TExecutionInstance.hpp"
#include "framework/module/module_execution.hpp"
#include "debug/macros.hpp"

namespace module_lifecycle_tests
{

class CWorkerPlatform final
{
public:
    explicit CWorkerPlatform(const modules::SModuleInstance instance) noexcept : m_instance{ instance } {}

    static modules::EExecutionStatus MV_STD_ABI_CALL create(const modules::SExecutionContext* const context,
        void** const runtime) noexcept
    {
        if (!context || !runtime || (context->size != sizeof(*context)) || (context->version != 1u) || !context->instance.value)
        {
            return modules::EExecutionStatus::invalid_argument;
        }
        *runtime = modules::TExecutionInstance<CWorkerPlatform>::create(context->instance);
        return *runtime ? modules::EExecutionStatus::success : modules::EExecutionStatus::failed;
    }
    static modules::EExecutionStatus MV_STD_ABI_CALL handle(void* const runtime, const modules::SInvocation* const invocation,
        modules::SExecutionProgress* const progress) noexcept
    {
        if (!runtime || !modules::valid_execution_call(invocation, progress))
        {
            return modules::EExecutionStatus::invalid_argument;
        }
        CWorkerPlatform& self = *modules::TExecutionInstance<CWorkerPlatform>::get(runtime);
        *progress = {};
        if (invocation->event == modules::EExecutionEvent::start)
        {
            MV_LOG(info, "Worker Platform fixture ready instance {}", self.m_instance.value);
        }
        if (invocation->event == modules::EExecutionEvent::prepare_shutdown)
        {
            self.m_preparation = invocation->notification.preparation;
            MV_LOG(info, "Worker Platform fixture preparing instance {} token {}", self.m_instance.value, self.m_preparation);
        }
        if (invocation->event == modules::EExecutionEvent::stop) self.m_stopping = true;
        progress->ready = !self.m_preparation && !self.m_stopping;
        progress->preparation = self.m_preparation;
        progress->disposition = self.m_preparation ? modules::EPreparationDisposition::complete :
            modules::EPreparationDisposition::no_special_handling;
        progress->work_complete = self.m_stopping;
        return modules::EExecutionStatus::success;
    }
    static modules::EExecutionStatus MV_STD_ABI_CALL destroy(void* const runtime) noexcept
    {
        const CWorkerPlatform* const self = modules::TExecutionInstance<CWorkerPlatform>::get(runtime);
        if (!self || !self->m_stopping)
        {
            return modules::EExecutionStatus::failed;
        }
        modules::TExecutionInstance<CWorkerPlatform>::destroy(runtime);
        return modules::EExecutionStatus::success;
    }

private:
    modules::SModuleInstance m_instance;
    std::uint64_t m_preparation{};
    bool m_stopping{};
};

inline modules::SExecutionV1 worker_platform_execution() noexcept
{
    return { sizeof(modules::SExecutionV1), 1u, 0u, &CWorkerPlatform::create, &CWorkerPlatform::handle, &CWorkerPlatform::destroy };
}

}   //  namespace module_lifecycle_tests
