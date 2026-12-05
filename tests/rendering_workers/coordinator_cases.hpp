
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    coordinator_cases.hpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    05 Dec 26
//
//  Controlled partial startup, late membership and native retirement of the real DLL coordinator.

#pragma once

#include "tests/environment/test_paths.hpp"
#include "tests/environment/test_environment.hpp"
#include "tests/support/test_context.hpp"
#include "host/module/bound_module.hpp"
#include "rendering/runtime/rendering_execution.hpp"
#include "debug/service.hpp"
#include "containers/TInstance.hpp"
#include <vector>

namespace render_worker_tests
{

struct SCoordinatorFacade
{
    std::vector<modules::SExecutionIntent> admitted;
    bool accept_second{};
    static modules::ESubmission MV_STD_ABI_CALL intent(void* const cookie, const modules::SExecutionIntent& request) noexcept
    {
        SCoordinatorFacade& self = *static_cast<SCoordinatorFacade*>(cookie);
        if (!self.accept_second && (request.kind == modules::SExecutionIntent::EKind::create_child) && (request.correlation == 1))
        {
            return modules::ESubmission::busy;
        }
        self.admitted.push_back(request);
        return modules::ESubmission::accepted;
    }
};

enum class EConnectionBoundary { none, ready, late_success, cancelled, failed, wrong_endpoint };

inline void partial_start(tests::TTestContext& test, modules::CBoundModule& binding, const modules::SExecutionV1& execution,
    const unsigned children, const bool late, const EConnectionBoundary connection = EConnectionBoundary::none) noexcept
{
    using modules::EExecutionEvent;
    using modules::EExecutionStatus;
    using Kind = modules::SExecutionIntent::EKind;
    static const modules::SCommunicationV1 functions{ nullptr, nullptr, &SCoordinatorFacade::intent };
    SCoordinatorFacade output;
    modules::CCommunication communication{ functions, &output };
    modules::SExecutionContext context;
    context.communication = &communication;
    context.address = system_ids::ops::make_system_id(module_ids::rendering, thread_ids::host);
    context.instance = { 15u };
    context.endpoint = { 20u };
    void* runtime = nullptr;
    TEST_EXPECT(test, binding.prepare_host_call(thread_ids::host, &context));
    TEST_EXPECT(test, execution.create(&context, &runtime) == EExecutionStatus::success);
    if (!runtime) return;
    modules::SExecutionProgress progress;
    const auto invoke = [&](const EExecutionEvent event, const modules::SExecutionNotification notice = {},
        const bool ready = false, const EExecutionStatus expected = EExecutionStatus::success)
    {
        modules::SInvocation invocation;
        invocation.event = event;
        invocation.notification = notice;
        TEST_EXPECT(test, binding.prepare_host_call(thread_ids::host, &context));
        TEST_EXPECT(test, execution.handle(runtime, &invocation, &progress) == expected);
        TEST_EXPECT(test, (progress.ready != 0u) == ready);
    };
    invoke(EExecutionEvent::start);
    TEST_EXPECT(test, output.admitted.size() == 1u);
    output.accept_second = true;
    invoke(EExecutionEvent::service_async);
    if (output.admitted.size() != 2u)
    {
        TEST_EXPECT(test, false);
        return;
    }
    const modules::SChildExecution configurations[]{ output.admitted[0].child, output.admitted[1].child };
    TEST_EXPECT(test, (configurations[0].thread == thread_ids::render_prep) && configurations[0].designated_service &&
        (configurations[1].thread == thread_ids::rendering) && !configurations[1].designated_service &&
        configurations[0].context && configurations[1].context && (configurations[0].context != configurations[1].context));
    modules::SExecutionNotification prepare;
    prepare.instance = context.instance;
    prepare.first = context.endpoint;
    prepare.aggregate = 17u;
    prepare.preparation = 18u;
    const auto created = [&](const unsigned i)
    {
        modules::SExecutionNotification notice;
        notice.correlation = static_cast<std::int32_t>(i);
        notice.first = { (i < children) ? (100u + i) : 0u };
        notice.status = (i < children) ? services::EServiceStatus::success : services::EServiceStatus::closing;
        invoke(EExecutionEvent::child_created, notice);
    };
    const bool connecting = connection != EConnectionBoundary::none;
    modules::SExecutionNotification connected;
    if (connecting)
    {
        for (unsigned i = 0u; i < 2u; ++i)
        {
            created(i);
            modules::SExecutionNotification participant;
            participant.first = { 100u + i };
            participant.correlation = static_cast<std::int32_t>(i);
            participant.status = services::EServiceStatus::success;
            TEST_EXPECT(test, output.admitted.size() == 2u);
            invoke(EExecutionEvent::child_ready, participant);
        }
        TEST_EXPECT(test, (output.admitted.size() == 3u) && (output.admitted.back().kind == Kind::connect) &&
            (output.admitted.back().pod_admission == connections::EPodAdmission::same_module_structural));
        connected.connection = { 50u };
        connected.first = { 100u };
        connected.second = { 101u };
        connected.correlation = 2;
        connected.connection_status = connections::EStatus::success;
        if (connection == EConnectionBoundary::ready) invoke(EExecutionEvent::connection_result, connected, true);
        if ((connection == EConnectionBoundary::failed) || (connection == EConnectionBoundary::wrong_endpoint))
        {
            if (connection == EConnectionBoundary::failed) connected.connection_status = connections::EStatus::rejected;
            else ++connected.second.value;
            invoke(EExecutionEvent::connection_result, connected, false, EExecutionStatus::failed);
        }
    }
    else if (!late && children) created(0u);
    invoke(EExecutionEvent::admission_closed, prepare);
    invoke(EExecutionEvent::prepare_shutdown, prepare);
    TEST_EXPECT(test, progress.disposition == modules::EPreparationDisposition::pending);
    for (unsigned i = 0u; i < children; ++i)
    {
        modules::SExecutionNotification member = prepare;
        member.first = { 100u + i };
        member.revision = i + 1u;
        member.thread = configurations[i].thread;
        member.preparation = i ? 0u : 300u; // First child may already be preparing.
        invoke(EExecutionEvent::preparation_member, member);
    }
    prepare.revision = children;
    invoke(EExecutionEvent::membership_settled, prepare);
    if (!connecting)
    {
        if (late || !children) created(0u);
        created(1u);
    }
    const unsigned first_control = connecting ? 3u : 2u;
    TEST_EXPECT(test, output.admitted.size() == (first_control + children));
    for (unsigned i = 0u; i < children; ++i)
    {
        TEST_EXPECT(test, progress.disposition == modules::EPreparationDisposition::pending);
        const modules::SExecutionIntent request = output.admitted[first_control + i];
        TEST_EXPECT(test, (request.kind == Kind::prepare_child) && (request.aggregate == prepare.aggregate) &&
            (request.endpoint.value == (100u + i)));
        modules::SExecutionNotification result;
        result.correlation = request.correlation;
        result.instance = context.instance;
        result.first = request.endpoint;
        result.aggregate = prepare.aggregate;
        result.preparation = 300u + i;
        result.status = services::EServiceStatus::success;
        invoke(EExecutionEvent::child_prepare_result, result);
    }
    if ((connection == EConnectionBoundary::late_success) || (connection == EConnectionBoundary::cancelled))
    {
        TEST_EXPECT(test, progress.disposition == modules::EPreparationDisposition::pending);
        if (connection == EConnectionBoundary::cancelled) connected.connection_status = connections::EStatus::cancelled;
        invoke(EExecutionEvent::connection_result, connected);
    }
    TEST_EXPECT(test, (progress.preparation == prepare.preparation) &&
        (progress.disposition == modules::EPreparationDisposition::complete) && (output.admitted.size() == (first_control + children)));
    invoke(EExecutionEvent::stop);
    TEST_EXPECT(test, output.admitted.size() == (first_control + (children << 1u)));
    for (unsigned i = 0u; i < children; ++i)
    {
        const modules::SExecutionIntent request = output.admitted[first_control + children + i];
        TEST_EXPECT(test, (request.kind == Kind::stop_child) && (request.endpoint.value == (100u + i)));
        modules::SExecutionNotification result;
        result.correlation = static_cast<std::int32_t>(i);
        result.first = request.endpoint;
        result.status = services::EServiceStatus::success;
        invoke(EExecutionEvent::child_ended, result);
        TEST_EXPECT(test, !progress.work_complete);
        const auto& config = *static_cast<const rendering::SWorkerConfiguration*>(configurations[i].context);
        TEST_EXPECT(test, (config.instance.value == context.instance.value) && (config.thread == configurations[i].thread));
        invoke(EExecutionEvent::child_retired, result);
        TEST_EXPECT(test, !progress.work_complete);
        result.correlation = request.correlation;
        invoke(EExecutionEvent::child_stop_result, result);
    }
    TEST_EXPECT(test, progress.work_complete);
    TEST_EXPECT(test, execution.destroy(runtime) == EExecutionStatus::success);
}

inline void coordinator_cases(tests::TTestContext& test)
{
    TInstance<debug_system::CDebugServiceState> debug = TInstance<debug_system::CDebugServiceState>::create();
    if (!debug) { TEST_EXPECT(test, false); return; }
    const std::string normal = test_environment::test_log_path("RenderingCoordinator");
    const std::string direct = test_environment::test_log_path("RenderingCoordinator_direct");
    TEST_EXPECT(test, debug->configure_log_paths(normal.c_str(), direct.c_str()) && debug->open_logs() &&
        debug->start({ thread_ids::debug_service, "worker_checks" }));
    modules::CBoundModule binding;
    const modules::SAdvertisedIdentity host{ module_ids::executable, { modules::k_binding_abi_major, 0u },
        modules::k_binding_abi_major, modules::k_binding_abi_major };
    const std::string filename = test_environment::binary_path(test_environment::module_filename("MorphicRendering").c_str());
    const platform::path::NativePath path = platform::path::makeNativePath(filename.c_str());
    const bool installed = path.is_ready() && binding.bind(path, module_ids::rendering,
        modules::implementation_identity(module_ids::rendering, "rendering.main"), host) &&
        binding.install(test_environment::system_registry_view(), module_ids::rendering, test_environment::rendering_memory_context(),
            system_context::sequence_counter, debug.operator->());
    TEST_EXPECT(test, installed);
    if (installed)
    {
        modules::SExecutionV1 descriptor;
        TEST_EXPECT(test, binding.query_execution(descriptor) == modules::EBindingResult::success);
        TEST_EXPECT(test, descriptor.is_valid() && descriptor.create && !descriptor.initial_child);
        if (descriptor.create)
        {
            for (unsigned count = 0u; count <= 2u; ++count)
            {
                partial_start(test, binding, descriptor, count, false);
                partial_start(test, binding, descriptor, count, true);
            }
            for (const EConnectionBoundary boundary : { EConnectionBoundary::ready, EConnectionBoundary::late_success,
                EConnectionBoundary::cancelled, EConnectionBoundary::failed, EConnectionBoundary::wrong_endpoint })
            {
                partial_start(test, binding, descriptor, 2u, false, boundary);
            }
        }
        TEST_EXPECT(test, binding.unbind());
    }
    TEST_EXPECT(test, debug->stop());
}

}   //  namespace render_worker_tests
