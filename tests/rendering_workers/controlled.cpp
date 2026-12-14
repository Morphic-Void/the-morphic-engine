
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    controlled.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    05 Dec 26
//
//  Drive worker callbacks and the bound Rendering coordinator through public facades.

#include "framework/system/system_ids.hpp"
#include "tests/environment/local_type_ids.hpp"
#include "rendering/runtime/render_worker.hpp"
#include "rendering/runtime/render_prep.hpp"
#include "tests/rendering_workers/peer_operations.hpp"
#include "tests/support/test_context.hpp"
#include "tests/support/test_scopes.hpp"
#include "tests/environment/test_environment.hpp"
#include "tests/environment/test_paths.hpp"
#include "host/module/bound_module.hpp"
#include "debug/service.hpp"
#include "tests/rendering_workers/coordinator_cases.hpp"

#include <vector>

namespace
{

using namespace render_worker_tests;
using modules::EExecutionEvent;
using modules::EExecutionStatus;
using modules::ESubmission;
using modules::SExecutionIntent;
using modules::SExecutionNotification;

//==============================================================================
//  Controlled worker operations
//==============================================================================

struct SGate
{
    unsigned requests{}, admitted{}, results{};
    bool finish{}, acquire{}, dependency_available{};
    std::uint64_t provider{}, dependency{};
};

struct SConfiguration : rendering::SWorkerConfiguration
{
    SGate* gate{};
};

class CControlledOperations final : public CPeerOperations
{
public:
    explicit CControlledOperations(const modules::SExecutionContext& context) noexcept
        : m_gate{ *static_cast<const SConfiguration*>(context.creation_context)->gate } {}

    bool service(const modules::CCommunication& communication, const connections::SToken token,
        const bool closed, rendering::CPlatformDependency& platform) noexcept
    {
        if (m_gate.acquire) platform.request();
        m_gate.dependency_available = platform.available();
        m_gate.provider = platform.provider().value;
        m_gate.dependency = platform.dependency();
        for (unsigned i = 0u; i < m_gate.requests; ++i)
        {
            if (!closed && request(i + 100u)) ++m_gate.admitted;
        }
        m_gate.requests = 0u;
        m_gate.results = results();
        return publish(communication, token, m_gate.finish);
    }
private:
    SGate& m_gate;
};

//==============================================================================
//  Communication facade and worker fixture
//==============================================================================

struct SFacade
{
    std::vector<SExecutionIntent> controls;
    std::vector<threading::CErasedPodMsg> messages;
    ESubmission requests{ ESubmission::accepted }, results{ ESubmission::accepted }, markers{ ESubmission::accepted };
    ESubmission intents{ ESubmission::accepted }, acquisition{ ESubmission::accepted };
    unsigned owner_calls{}, owner_publications{}, external_attempts{};
    ESubmission external_result{ ESubmission::busy };
    static modules::SConnectionQuery MV_STD_ABI_CALL query(void* const, const modules::SDestination& destination) noexcept
    {
        return { destination.token, system_ids::executive, 1u, 0u };
    }
    static ESubmission MV_STD_ABI_CALL intent(void* const cookie, const SExecutionIntent& value) noexcept
    {
        SFacade& self = *static_cast<SFacade*>(cookie);
        if (modules::accepted(self.intents)) self.controls.push_back(value);
        return self.intents;
    }
    static ESubmission MV_STD_ABI_CALL pod(void* const cookie, const modules::SDestination& destination,
        const threading::CErasedPodMsg& value) noexcept
    {
        SFacade& self = *static_cast<SFacade*>(cookie);
        if ((destination.kind == modules::SDestination::EKind::connection) && (destination.token.value == 80u) &&
            value.is_payload_a<modules::RunTestsResult>())
        {
            ++self.external_attempts;
            return self.external_result;
        }
        if ((destination.kind != modules::SDestination::EKind::connection) || (destination.token.value != 70u))
        {
            return ESubmission::invalid;
        }
        const ESubmission status = value.is_payload_a<rendering::RequestsClosed>() ? self.markers :
            (value.is_payload_a<PeerWorkResult>() ? self.results : self.requests);
        if (modules::accepted(status)) self.messages.push_back(value);
        return status;
    }
    static ESubmission MV_STD_ABI_CALL owner(void* const cookie, const modules::SDestination& destination,
        threading::CErasedOwnerMsg&& message) noexcept
    {
        SFacade& self = *static_cast<SFacade*>(cookie);
        const auto* const request = message.owner().payload<modules::AcquireModuleDependencyRequest>();
        if (!request || (request->selector.role != mount_point_ids::platform) ||
            (request->selector.kind != modules::EModuleSelection::role_default) ||
            (destination.kind != modules::SDestination::EKind::host))
        {
            return ESubmission::invalid;
        }
        ++self.owner_calls;
        if (modules::accepted(self.acquisition))
        {
            ++self.owner_publications;
            message = {};
        }
        return self.acquisition;
    }
};

static const modules::SCommunicationV1 k_facade{ &SFacade::pod, &SFacade::owner, &SFacade::intent, &SFacade::query };

template<typename Domain>
struct TWorkerFixture
{
    using Worker = rendering::TRenderWorker<Domain, CControlledOperations>;
    SGate gate;
    SFacade output;
    modules::CCommunication communication{ k_facade, &output };
    SConfiguration configuration;
    modules::SExecutionContext context;
    modules::SExecutionProgress progress;
    SExecutionNotification link;
    connections::SSource source;
    void* runtime{};

    explicit TWorkerFixture(const bool prep = false, threading::CBatchClient* const batch = nullptr) noexcept
    {
        configuration.instance = { 19u };
        configuration.thread = prep ? thread_ids::render_prep : thread_ids::rendering;
        configuration.gate = &gate;
        context.batch = batch;
        context.instance = configuration.instance;
        context.endpoint = { prep ? 10u : 11u };
        context.address = system_ids::ops::make_system_id(module_ids::rendering, configuration.thread);
        context.communication = &communication;
        context.creation_context = &configuration;
        link.connection = { 70u };
        link.pod_admission = connections::EPodAdmission::same_module_structural;
        link.first = { prep ? 11u : 10u };
        link.peer = system_ids::ops::make_system_id(module_ids::rendering, (prep ? thread_ids::rendering : thread_ids::render_prep));
        source = { connections::SSource::EKind::direct, link.peer, link.first, link.connection };
        runtime = modules::TExecutionInstance<Worker>::create(context);
    }
    ~TWorkerFixture() noexcept { modules::TExecutionInstance<Worker>::destroy(runtime); }
    EExecutionStatus event(const EExecutionEvent kind, const SExecutionNotification& notice = {},
        const threading::CErasedPodMsg* const message = nullptr, const connections::SSource from = {}) noexcept
    {
        modules::SInvocation invocation;
        invocation.event = kind;
        invocation.notification = notice;
        invocation.message = message;
        invocation.source = from;
        return Worker::handle(runtime, &invocation, &progress);
    }
    EExecutionStatus deliver(const threading::CErasedPodMsg& message) noexcept
    {
        return event(EExecutionEvent::message, {}, &message, source);
    }
    void start(tests::TTestContext& test) noexcept
    {
        TEST_EXPECT(test, event(EExecutionEvent::start) == EExecutionStatus::success);
        TEST_EXPECT(test, !progress.ready && (output.controls.size() == 1u));
        SExecutionNotification ack;
        ack.correlation = 0;
        ack.connection_status = connections::EStatus::success;
        TEST_EXPECT(test, event(EExecutionEvent::participation, ack) == EExecutionStatus::success);
        TEST_EXPECT(test, progress.ready && !output.owner_calls);
    }
    void activate(tests::TTestContext& test) noexcept
    {
        start(test);
        TEST_EXPECT(test, event(EExecutionEvent::connection_offered, link) == EExecutionStatus::success);
        TEST_EXPECT(test, (output.controls.size() == 2u) && (output.controls.back().decision == connections::EStatus::success));
        TEST_EXPECT(test, event(EExecutionEvent::connection_available, link) == EExecutionStatus::success);
    }
    void retire(tests::TTestContext& test) noexcept
    {
        TEST_EXPECT(test, event(EExecutionEvent::stop) == EExecutionStatus::success);
        TEST_EXPECT(test, progress.work_complete && !progress.ready);
        TEST_EXPECT(test, event(EExecutionEvent::connection_closing, link) == EExecutionStatus::success);
        TEST_EXPECT(test, event(EExecutionEvent::connection_retired, link) == EExecutionStatus::success);
        TEST_EXPECT(test, Worker::destroy(runtime) == EExecutionStatus::success);
        runtime = nullptr;
    }
    void prepare(tests::TTestContext& test) noexcept
    {
        SExecutionNotification preparation;
        preparation.instance = context.instance;
        preparation.first = context.endpoint;
        preparation.preparation = context.endpoint.value + 100u;
        TEST_EXPECT(test, event(EExecutionEvent::prepare_shutdown, preparation) == EExecutionStatus::success);
        TEST_EXPECT(test, progress.preparation == preparation.preparation);
    }
};

using SWorker = TWorkerFixture<rendering::SRenderingWork>;

void external_pressure(tests::TTestContext& test)
{
    threading::SBatchShared shared;
    threading::CThreadControlState control;
    std::atomic<std::uint32_t> pending{};
    threading::CBatchClient batch{ shared, control, pending, module_ids::rendering, nullptr };
    TWorkerFixture<rendering::CRenderPrep> prep{ true, &batch };
    prep.activate(test);
    SExecutionNotification external = prep.link;
    external.peer = system_ids::executive;
    external.first = { 25u };
    external.connection = { 80u };
    // An external client cannot request the sibling's local message authority.
    SExecutionNotification wrong_mode = external;
    ++wrong_mode.connection.value;
    TEST_EXPECT(test, prep.event(EExecutionEvent::connection_offered, wrong_mode) == EExecutionStatus::success);
    TEST_EXPECT(test, prep.output.controls.back().decision == connections::EStatus::rejected);
    external.pod_admission = connections::EPodAdmission::registered_system;
    TEST_EXPECT(test, prep.event(EExecutionEvent::connection_offered, external) == EExecutionStatus::success);
    TEST_EXPECT(test, prep.event(EExecutionEvent::connection_available, external) == EExecutionStatus::success);
    const connections::SSource client{ connections::SSource::EKind::direct, external.peer, external.first, external.connection };
    const auto unsupported = threading::make_pod_message(7, PeerWorkRequest{ 9u });
    TEST_EXPECT(test, prep.event(EExecutionEvent::message, {}, &unsupported, client) == EExecutionStatus::success);
    TEST_EXPECT(test, prep.output.external_attempts && prep.progress.direct_input);
    prep.output.intents = ESubmission::busy;
    TEST_EXPECT(test, prep.event(EExecutionEvent::message, {}, &unsupported, client) == EExecutionStatus::success);
    prep.prepare(test);
    TEST_EXPECT(test, prep.deliver(threading::make_pod_message(-1, rendering::RequestsClosed{})) == EExecutionStatus::success);
    TEST_EXPECT(test, prep.progress.direct_input && !prep.progress.work_pending &&
        (prep.progress.disposition == modules::EPreparationDisposition::pending));
    prep.output.intents = ESubmission::accepted;
    prep.output.external_result = ESubmission::closed;
    TEST_EXPECT(test, prep.event(EExecutionEvent::service_async) == EExecutionStatus::success);
    TEST_EXPECT(test, (prep.output.controls.back().kind == SExecutionIntent::EKind::close_connection) &&
        (prep.output.controls.back().connection.value == external.connection.value));
    TEST_EXPECT(test, prep.progress.disposition == modules::EPreparationDisposition::complete);
}

template<typename First, typename Second>
void drain_order(tests::TTestContext& test, First& a, Second& b)
{
    a.gate.requests = b.gate.requests = 9u;
    a.output.requests = b.output.requests = ESubmission::busy;
    a.activate(test);
    b.activate(test);
    TEST_EXPECT(test, (a.gate.admitted == 8u) && (b.gate.admitted == 8u));
    TEST_EXPECT(test, a.output.messages.empty() && b.output.messages.empty() && !a.progress.work_pending && !b.progress.work_pending);
    a.output.requests = b.output.requests = ESubmission::accepted;
    TEST_EXPECT(test, a.event(EExecutionEvent::service_async) == EExecutionStatus::success);
    TEST_EXPECT(test, b.event(EExecutionEvent::service_async) == EExecutionStatus::success);
    if ((a.output.messages.size() != 8u) || (b.output.messages.size() != 8u))
    {
        TEST_EXPECT(test, false);
        return;
    }
    a.output.results = b.output.results = a.output.markers = ESubmission::busy;
    for (unsigned i = 0u; i < 8u; ++i)
    {
        TEST_EXPECT(test, a.deliver(b.output.messages[i]) == EExecutionStatus::success);
        TEST_EXPECT(test, b.deliver(a.output.messages[i]) == EExecutionStatus::success);
    }
    a.prepare(test);
    TEST_EXPECT(test, a.progress.direct_input && !a.progress.work_pending &&
        (a.progress.disposition == modules::EPreparationDisposition::pending));
    a.output.markers = ESubmission::accepted;
    TEST_EXPECT(test, a.event(EExecutionEvent::service_async) == EExecutionStatus::success);
    if (a.output.messages.size() != 9u) { TEST_EXPECT(test, false); return; }
    TEST_EXPECT(test, b.deliver(a.output.messages[8]) == EExecutionStatus::success);
    TEST_EXPECT(test, !b.progress.preparation && (b.output.messages.size() == 9u));
    b.prepare(test);
    TEST_EXPECT(test, a.deliver(b.output.messages.back()) == EExecutionStatus::success);
    a.output.results = b.output.results = ESubmission::accepted;
    TEST_EXPECT(test, b.event(EExecutionEvent::service_async) == EExecutionStatus::success);
    TEST_EXPECT(test, a.event(EExecutionEvent::service_async) == EExecutionStatus::success);
    if ((a.output.messages.size() != 17u) || (b.output.messages.size() != 17u))
    {
        TEST_EXPECT(test, false);
        return;
    }
    for (unsigned i = 9u; i < 17u; ++i)
    {
        PeerWorkResult value;
        TEST_EXPECT(test, b.output.messages[i].copy_payload_to(value) && (value.status == EWorkStatus::cancelled));
        TEST_EXPECT(test, a.deliver(b.output.messages[i]) == EExecutionStatus::success);
    }
    TEST_EXPECT(test, (a.progress.disposition == modules::EPreparationDisposition::complete) &&
        (b.progress.disposition == modules::EPreparationDisposition::pending));
    for (unsigned i = 9u; i < 17u; ++i)
    {
        TEST_EXPECT(test, b.deliver(a.output.messages[i]) == EExecutionStatus::success);
    }
    TEST_EXPECT(test, (a.gate.results == 8u) && (b.gate.results == 8u) &&
        (b.progress.disposition == modules::EPreparationDisposition::complete));
    a.retire(test);
    b.retire(test);
}

void drain(tests::TTestContext& test, const bool prep_first)
{
    threading::SBatchShared shared;
    threading::CThreadControlState control;
    std::atomic<std::uint32_t> pending{};
    threading::CBatchClient batch{ shared, control, pending, module_ids::rendering, nullptr };
    TWorkerFixture<rendering::CRenderPrep> prep{ true, &batch };
    SWorker rendering;
    if (prep_first) drain_order(test, prep, rendering);
    else drain_order(test, rendering, prep);
}

enum class EInvalid { duplicate_marker, after_marker, duplicate_request, unknown_request, unknown_result,
    duplicate_result, token, endpoint, address, kind };

void invalid(tests::TTestContext& test, const EInvalid fault)
{
    SWorker worker;
    worker.gate.requests = 1u;
    worker.activate(test);
    auto message = threading::make_pod_message(0, PeerWorkResult{ 100u, EWorkStatus::success });
    switch (fault)
    {
        case EInvalid::duplicate_marker:
        case EInvalid::after_marker:
        {
            message = threading::make_pod_message(-1, rendering::RequestsClosed{});
            TEST_EXPECT(test, worker.deliver(message) == EExecutionStatus::success);
            if (fault == EInvalid::after_marker) message = threading::make_pod_message(0, PeerWorkRequest{ 1u });
            break;
        }
        case EInvalid::duplicate_request:
        {
            message = threading::make_pod_message(0, PeerWorkRequest{ 1u });
            TEST_EXPECT(test, worker.deliver(message) == EExecutionStatus::success);
            break;
        }
        case EInvalid::unknown_request:
        {
            message = threading::make_pod_message(3, PeerWorkRequest{ 1u });
            break;
        }
        case EInvalid::unknown_result:
        {
            message.set_async_slot(3);
            break;
        }
        case EInvalid::duplicate_result:
        {
            TEST_EXPECT(test, worker.deliver(message) == EExecutionStatus::success);
            break;
        }
        case EInvalid::token:
        {
            ++worker.source.connection.value;
            break;
        }
        case EInvalid::endpoint:
        {
            ++worker.source.endpoint.value;
            break;
        }
        case EInvalid::address:
        {
            worker.source.address = system_ids::executive;
            break;
        }
        case EInvalid::kind:
        {
            worker.source.kind = connections::SSource::EKind::self;
            break;
        }
    }
    TEST_EXPECT(test, worker.deliver(message) == EExecutionStatus::failed);
    TEST_EXPECT(test, worker.event(EExecutionEvent::connection_closing, worker.link) == EExecutionStatus::success);
    TEST_EXPECT(test, worker.event(EExecutionEvent::stop) == EExecutionStatus::success);
    TEST_EXPECT(test, worker.progress.work_complete && !worker.progress.ready);
}

void activation_boundaries(tests::TTestContext& test)
{
    for (const bool rejected : { false, true })
    {
        SWorker worker;
        TEST_EXPECT(test, worker.event(EExecutionEvent::start) == EExecutionStatus::success);
        SExecutionNotification ack;
        ack.correlation = rejected ? 0 : 5;
        ack.connection_status = rejected ? connections::EStatus::unavailable : connections::EStatus::success;
        TEST_EXPECT(test, worker.event(EExecutionEvent::participation, ack) == EExecutionStatus::failed);
        TEST_EXPECT(test, !worker.progress.ready);
    }
    for (unsigned fault = 0u; fault < 5u; ++fault)
    {
        SWorker worker;
        if (fault == 3u) worker.activate(test);
        else worker.start(test);
        SExecutionNotification offered = worker.link;
        ++offered.connection.value;
        if (fault == 0u) ++offered.connection_version;
        if (fault == 1u) offered.bulk.capacity = 16u;
        if (fault == 2u) offered.first = worker.context.endpoint;
        if (fault == 4u) offered.pod_admission = connections::EPodAdmission::registered_system;
        // Even an otherwise valid second offer cannot replace the active sibling.
        TEST_EXPECT(test, worker.event(EExecutionEvent::connection_offered, offered) == EExecutionStatus::success);
        TEST_EXPECT(test, worker.output.controls.back().decision == connections::EStatus::rejected);
        TEST_EXPECT(test, worker.event(EExecutionEvent::connection_available, offered) == EExecutionStatus::failed);
    }
    {
        SWorker worker;
        worker.start(test);
        TEST_EXPECT(test, worker.event(EExecutionEvent::connection_offered, worker.link) == EExecutionStatus::success);
        SExecutionNotification changed = worker.link;
        changed.pod_admission = connections::EPodAdmission::registered_system;
        TEST_EXPECT(test, worker.event(EExecutionEvent::connection_available, changed) == EExecutionStatus::failed);
        TEST_EXPECT(test, !worker.progress.ready && worker.output.messages.empty());
    }
    for (unsigned boundary = 0u; boundary < 4u; ++boundary)
    {
        SWorker worker;
        worker.start(test);
        if (boundary)
        {
            TEST_EXPECT(test, worker.event(EExecutionEvent::connection_offered, worker.link) == EExecutionStatus::success);
        }
        worker.prepare(test);
        if (!boundary)
        {
            TEST_EXPECT(test, worker.progress.disposition == modules::EPreparationDisposition::complete);
            continue;
        }
        TEST_EXPECT(test, worker.progress.disposition == modules::EPreparationDisposition::pending);
        if (boundary > 1u)
        {
            TEST_EXPECT(test, worker.event(EExecutionEvent::connection_available, worker.link) == EExecutionStatus::success);
            TEST_EXPECT(test, worker.output.messages.size() == 1u);
            if (boundary == 3u)
            {
                TEST_EXPECT(test, worker.deliver(threading::make_pod_message(-1, rendering::RequestsClosed{})) == EExecutionStatus::success);
            }
        }
        const EExecutionStatus closing = (boundary == 2u) ? EExecutionStatus::failed : EExecutionStatus::success;
        TEST_EXPECT(test, worker.event(EExecutionEvent::connection_closing, worker.link) == closing);
        TEST_EXPECT(test, worker.progress.disposition == modules::EPreparationDisposition::complete);
        TEST_EXPECT(test, worker.event(EExecutionEvent::connection_retired, worker.link) == EExecutionStatus::success);
        TEST_EXPECT(test, !worker.progress.ready);
    }
}

void one_marker_result(tests::TTestContext& test, const bool local_first)
{
    SWorker worker;
    worker.gate.requests = 1u;
    worker.activate(test);
    const auto marker = threading::make_pod_message(-1, rendering::RequestsClosed{});
    const auto result = threading::make_pod_message(0, PeerWorkResult{ 100u, EWorkStatus::success });
    if (local_first) worker.prepare(test);
    else
    {
        worker.output.markers = ESubmission::busy;
        TEST_EXPECT(test, worker.deliver(marker) == EExecutionStatus::success);
    }
    TEST_EXPECT(test, worker.deliver(result) == EExecutionStatus::success);
    TEST_EXPECT(test, worker.gate.results == 1u);
    if (local_first)
    {
        TEST_EXPECT(test, worker.deliver(marker) == EExecutionStatus::success);
    }
    else
    {
        worker.output.markers = ESubmission::accepted;
        worker.prepare(test);
    }
    TEST_EXPECT(test, worker.progress.disposition == modules::EPreparationDisposition::complete);
    TEST_EXPECT(test, worker.deliver(result) == EExecutionStatus::failed);
}

void wake_failure(tests::TTestContext& test, const unsigned which)
{
    SWorker worker;
    worker.activate(test);
    EExecutionStatus status{};
    if (which == 0u)
    {
        worker.gate.requests = 1u;
        worker.output.requests = ESubmission::published_wake_failed;
        status = worker.event(EExecutionEvent::service_async);
    }
    else if (which == 1u)
    {
        worker.gate.finish = true;
        worker.output.results = ESubmission::published_wake_failed;
        status = worker.deliver(threading::make_pod_message(0, PeerWorkRequest{ 1u }));
    }
    else
    {
        worker.output.markers = ESubmission::published_wake_failed;
        status = worker.event(EExecutionEvent::admission_closed);
    }
    TEST_EXPECT(test, status == EExecutionStatus::failed);
    TEST_EXPECT(test, worker.output.messages.size() == 1u);
    TEST_EXPECT(test, worker.event(EExecutionEvent::connection_closing, worker.link) == EExecutionStatus::success);
    TEST_EXPECT(test, worker.event(EExecutionEvent::stop) == EExecutionStatus::success);
    TEST_EXPECT(test, worker.progress.work_complete && (worker.output.messages.size() == 1u));
}

void acquisition(tests::TTestContext& test, const bool close_early, const bool committed)
{
    SWorker worker;
    worker.gate.acquire = true;
    worker.output.acquisition = ESubmission::busy;
    worker.activate(test);
    TEST_EXPECT(test, (worker.output.owner_calls == 1u) && !worker.output.owner_publications);
    worker.output.acquisition = ESubmission::accepted;
    TEST_EXPECT(test, worker.event(EExecutionEvent::service_async) == EExecutionStatus::success);
    TEST_EXPECT(test, worker.output.owner_publications == 1u);
    modules::ModuleResult result;
    result.action = modules::EModuleAction::acquire;
    result.notice = modules::EModuleNotice::acknowledged;
    auto message = threading::make_pod_message(0x20000000, result);
    TEST_EXPECT(test, worker.event(EExecutionEvent::message, {}, &message) == EExecutionStatus::success);
    TEST_EXPECT(test, !worker.gate.dependency_available);
    if (close_early)
    {
        worker.prepare(test);
        TEST_EXPECT(test, worker.deliver(threading::make_pod_message(-1, rendering::RequestsClosed{})) == EExecutionStatus::success);
        TEST_EXPECT(test, worker.progress.disposition == modules::EPreparationDisposition::pending);
    }
    static constexpr auto identity = modules::implementation_identity(module_ids::platform, "platform.fixture");
    result.notice = modules::EModuleNotice::completed;
    result.status = committed ? modules::EModuleStatus::success : modules::EModuleStatus::closing;
    result.module = module_ids::platform;
    result.identity = &identity;
    result.dependency = committed ? 27u : 0u;
    result.instance = { committed ? 20u : 0u };
    result.available = committed;
    message = threading::make_pod_message(0x20000000, result);
    TEST_EXPECT(test, worker.event(EExecutionEvent::message, {}, &message) == EExecutionStatus::success);
    TEST_EXPECT(test, (worker.gate.dependency == result.dependency) && (worker.gate.provider == result.instance.value));
    TEST_EXPECT(test, worker.gate.dependency_available == (!close_early && committed));
    if (close_early) TEST_EXPECT(test, worker.progress.disposition == modules::EPreparationDisposition::complete);
    SExecutionNotification loss;
    loss.provider = result.instance;
    loss.dependency = result.dependency + 1u;
    TEST_EXPECT(test, worker.event(EExecutionEvent::dependency_unavailable, loss) == EExecutionStatus::success);
    TEST_EXPECT(test, worker.gate.dependency_available == (!close_early && committed));
    loss.dependency = result.dependency;
    TEST_EXPECT(test, worker.event(EExecutionEvent::dependency_unavailable, loss) == EExecutionStatus::success);
    TEST_EXPECT(test, !worker.gate.dependency_available && (worker.output.owner_publications == 1u));
}

}   //  namespace

int run_rendering_workers()
{
    tests::TTestContext test;
    render_worker_tests::coordinator_cases(test);
    tests::TMemoryContextScope memory{ test_environment::rendering_memory_context() };
    activation_boundaries(test);
    one_marker_result(test, true);
    one_marker_result(test, false);
    external_pressure(test);
    drain(test, true);
    drain(test, false);
    for (const EInvalid fault : { EInvalid::duplicate_marker, EInvalid::after_marker, EInvalid::duplicate_request,
        EInvalid::unknown_request, EInvalid::unknown_result, EInvalid::duplicate_result, EInvalid::token,
        EInvalid::endpoint, EInvalid::address, EInvalid::kind })
    {
        invalid(test, fault);
    }
    for (unsigned which = 0u; which < 3u; ++which) wake_failure(test, which);
    acquisition(test, true, true);
    acquisition(test, true, false);
    acquisition(test, false, true);
    return test.report("RenderingWorkers");
}
