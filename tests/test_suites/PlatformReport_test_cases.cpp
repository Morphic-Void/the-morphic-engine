
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    PlatformReport_test_cases.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    18 Nov 26
//
//  Exercises worker ownership, status, compact mode lists and independent report validation.

#include "platform/runtime/report_capture.hpp"
#include "framework/platform/report_validation.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include "tests/support/test_context.hpp"
#include "tests/support/test_allocator.hpp"
#include "tests/support/test_scopes.hpp"
#include "tests/support/report_fixture.hpp"
#include <cstring>
#include <string>
#include <vector>

namespace
{

using namespace platform::reports;
using namespace platform_report_v1;
using platform::native::EReportStep;
using services::EServiceStatus;

static bool limitation(platform::runtime::SReportCandidate& candidate, const std::uint64_t end) noexcept
{
    PlatformReportHeader& header = candidate.header;
    header.platform = PlatformBackend::windows;
    header.query_profile = PlatformQueryProfile::windows_desktop_discovery_v1;
    header.monitors = { -1, 0, 0u };
    header.capture_end_ns = end;
    header.discovery = PlatformDiscovery::unsupported;
    header.coverage = PlatformCoverage::limited;
    header.inventory_query_id = 1u;
    header.consistency_query_id = 2u;
    header.adapters = header.sources = header.displays = header.paths = header.mode_catalogues = { -1, 0, 0u };
    header.queries = { 1, 0, 2u };
    PlatformQueryResult q{};
    q.id = 1u;
    q.kind = PlatformQueryKind::inventory;
    q.api = PlatformQueryApi::windows_ccd;
    q.subject_kind = PlatformSubjectKind::report;
    q.status = PlatformQueryStatus::unsupported;
    q.reason = PlatformQueryReason::api_not_supported;
    q.error_domain = PlatformErrorDomain::win32;
    q.native_error = 50u;
    q.native_flags = 0x51u;
    q.attempts = q.call_count = 1u;
    q.diagnostic.string_value_id = -1;
    if (!candidate.queries.push_back(q)) return false;
    q.id = 2u;
    q.kind = PlatformQueryKind::consistency_check;
    q.status = PlatformQueryStatus::blocked;
    q.reason = PlatformQueryReason::dependency_missing;
    q.blocked_by_query_id = 1u;
    q.error_domain = PlatformErrorDomain::none;
    q.native_error = q.native_flags = q.attempts = q.call_count = 0u;
    return candidate.queries.push_back(q);
}

// Drive the exported execution descriptor. The supplied facade holds selected Host
// replies across dispatcher turns. It never reads the worker's private state.
struct SWorkerProbe
{
    tests::TTestContext& tests;
    ::threading::CErasedOwnerMsg owner;
    std::vector<::threading::CErasedPodMsg> pods;
    const void* refused{};
    bool block_owner{}, saw_failure{}, fail_native{}, closed{};
    modules::ESubmission reject_status{ modules::ESubmission::accepted };
    bool reject_withdrawal{};
    std::uint32_t native_steps{};
#if MV_PLATFORM_LINUX
    bool pending_reply{};
    std::uint32_t opens{}, closes{}, polls{}, names{};
    bool retained_display{ true };

    static SWorkerProbe& source(const platform::native::SX11Report& state) noexcept
    {
        return *static_cast<SWorkerProbe*>(state.api.context);
    }

    EReportStep pending_step(platform::native::SReportSession& session) noexcept
    {
        using namespace platform::native;
        const SX11ReportApi api{
            this,
            [](void* const context) noexcept -> const char*
            {
                return (++static_cast<SWorkerProbe*>(context)->names == 1u) ? ":9" : ":11";
            },
            [](SX11Report& state, const char* const display) noexcept
            {
                ++source(state).opens;
                source(state).retained_display &= !std::strcmp(display, ":9");
                state.connection = reinterpret_cast<xcb_connection_t*>(&state);
                state.root = 1u;
            },
            [](const SX11Report&) noexcept { return 0; },
            [](SX11Report&) noexcept { return true; },
            [](const SX11Report& state, SX11Reply& reply) noexcept
            {
                SWorkerProbe& probe = source(state);
                if (++probe.polls != 4u) return false;
                // The extension fence payload is opaque to the cursor.
                reply.data = &probe.polls;
                reply.size = 32u;
                reply.randr = true;
                return true;
            },
            [](const SX11Report& state) noexcept { ++source(state).closes; }
        };
        const EReportStep step = x11_report_step(session, api);
        if ((opens == 1u) && (polls == 4u) && (step == EReportStep::more) && !session.reply_check_ns)
        {
            return EReportStep::topology_changed;
        }
        return step;
    }
#endif
    std::uint64_t now{ 100u };
    modules::SExecutionProgress progress;
    modules::CHostRestrictionPublication restriction;
    modules::SHostExecutionContext execution;
    const platform::native::SReportAdapter adapter{ &discover };
    platform::runtime::SReportWorkerConfig config{ adapter, { this, &clock } };
    const modules::CCommunication facade{ functions, this };
    const modules::SExecutionV1& descriptor{ platform::runtime::CReportCapture::descriptor() };
    void* worker{};

    explicit SWorkerProbe(tests::TTestContext& context) : tests{ context }
    {
        modules::SExecutionContext setup;
        setup.instance = { 7u };
        setup.endpoint = { 31u };
        execution.restriction = restriction.reader();
        setup.execution = &execution;
        setup.communication = &facade;
        setup.creation_context = &config;
        TEST_EXPECT(tests, (descriptor.create(&setup, &worker) == modules::EExecutionStatus::success));
    }

    static platform::threading::WaitError clock(void* const cookie, std::uint64_t& value) noexcept
    {
        value = static_cast<SWorkerProbe*>(cookie)->now;
        return {};
    }

    static EReportStep discover(platform::native::SReportSession& session) noexcept
    {
        auto& probe = *static_cast<SWorkerProbe*>(session.clock.context);
        ++probe.native_steps;
        if (probe.fail_native)
        {
            session.failure = { EStage::capture, EReason::native_failure };
            return EReportStep::failed;
        }
#if MV_PLATFORM_LINUX
        if (probe.pending_reply)
        {
            return probe.pending_step(session);
        }
#endif
        ++session.native_calls;
        probe.now += UINT64_C(6000000000);
        return limitation(session.candidate, probe.now) ? EReportStep::finished : EReportStep::failed;
    }

    static modules::ESubmission MV_STD_ABI_CALL post_pod(void* const cookie, const modules::SDestination&,
        const ::threading::CErasedPodMsg& message) noexcept
    {
        auto& probe = *static_cast<SWorkerProbe*>(cookie);
        if (message.is_payload_a<services::FacilityStatusRequest>())
        {
            if (probe.closed) return modules::ESubmission::closed;
            if (probe.reject_status != modules::ESubmission::accepted)
            {
                return probe.reject_status;
            }
        }
        if (probe.reject_withdrawal && message.is_payload_a<services::FacilityWithdrawRequest>())
        {
            probe.reject_withdrawal = false;
            return modules::ESubmission::closed;
        }
        probe.pods.push_back(message);
        return modules::ESubmission::accepted;
    }

    static modules::ESubmission MV_STD_ABI_CALL post_owner(void* const cookie, const modules::SDestination&,
        ::threading::CErasedOwnerMsg&& message) noexcept
    {
        auto& probe = *static_cast<SWorkerProbe*>(cookie);
        const void* payload = message.owner().payload<SchemaProcessRequest>();
        if (!payload) payload = message.owner().payload<services::FacilityPublishRequest>();
        TEST_EXPECT(probe.tests, (payload && !probe.owner.has_owner()));
        if (probe.refused) TEST_EXPECT(probe.tests, (probe.refused == payload));
        if (probe.block_owner)
        {
            probe.refused = payload;
            return modules::ESubmission::busy;
        }
        probe.refused = nullptr;
        probe.owner = std::move(message);
        return modules::ESubmission::accepted;
    }

    static inline const modules::SCommunicationV1 functions{ &post_pod, &post_owner };

    void invoke(const modules::EExecutionEvent event = modules::EExecutionEvent::service_async,
        const ::threading::CErasedPodMsg* const message = nullptr)
    {
        if (event == modules::EExecutionEvent::admission_closed) closed = true;
        modules::SInvocation invocation;
        invocation.event = event;
        invocation.message = message;
        invocation.time_budget_ns = 100000u;
        const auto result = descriptor.handle(worker, &invocation, &progress);
        saw_failure |= result == modules::EExecutionStatus::failed;
    }

    template<typename T>
    void reply(const std::int32_t slot, const T& value)
    {
        const auto message = ::threading::make_pod_message(slot, value);
        invoke(modules::EExecutionEvent::message, &message);
    }

    template<typename T>
    std::int32_t take(T& value)
    {
        for (unsigned turn = 0u; turn < 100u; ++turn)
        {
            for (auto it = pods.begin(); it != pods.end(); ++it)
            {
                if (!it->copy_payload_to(value)) continue;
                const auto slot = it->query_async_slot();
                pods.erase(it);
                return slot;
            }
            invoke();
        }
        TEST_EXPECT(tests, false);
        return -1;
    }

    template<typename T>
    T* await_owner()
    {
        for (unsigned turn = 0u; (turn < 100u) && !owner.has_owner(); ++turn) invoke();
        T* const result = owner.owner().payload<T>();
        TEST_EXPECT(tests, (result != nullptr));
        return result;
    }

    void restrict_host(const bool active)
    {
        modules::SHostRestrictionSnapshot snapshot;
        snapshot.generation = 1u;
        snapshot.depth = active ? 1u : 0u;
        snapshot.active_start_ns = active ? now : 0u;
        TEST_EXPECT(tests, restriction.publish(snapshot));
        modules::SHostRestrictionSnapshot observed;
        TEST_EXPECT(tests, ((execution.restriction.read(observed) == modules::ERestrictionRead::success) &&
            (observed.depth == snapshot.depth)));
    }

    void release(const CAssetAcquisitionId expected)
    {
        AssetReleaseRequest request;
        const std::int32_t slot = take(request);
        TEST_EXPECT(tests, (request.acquisition == expected));
        reply(slot, AssetReleaseResult{ expected, EAssetStatus::success });
    }

    void dispose(const CAssetId expected)
    {
        AssetDisposeRequest request;
        const std::int32_t slot = take(request);
        TEST_EXPECT(tests, (request.asset == expected));
        reply(slot, AssetDisposeResult{ expected, EAssetStatus::success });
    }

    void withdraw()
    {
        services::FacilityWithdrawRequest request;
        const std::int32_t slot = take(request);
        TEST_EXPECT(tests, (request.registration.value == 11u));
        reply(slot, services::FacilityWithdrawResult{ request.request, request.registration, EServiceStatus::success });
    }

    void finish()
    {
        invoke(modules::EExecutionEvent::stop);
        for (unsigned turn = 0u; (turn < 8u) && !progress.work_complete; ++turn) invoke();
        TEST_EXPECT(tests, (pods.empty() && !owner.has_owner() && progress.work_complete));
        TEST_EXPECT(tests, (descriptor.destroy(worker) == modules::EExecutionStatus::success));
    }
};

enum class EWorkerBoundary
{
    declaration_failure, declaration_busy, closed_retry, closed_busy, closed_accepted_busy, closed_delivery_failure,
    stop_before_accepted, registration_failure, before_activation,
    during_authoring, schema_cancel, validation, publication, consumer_cancel,
    closing_registration, closed_failure, rejected_status, rejected_withdrawal, closed_refresh,
#if MV_PLATFORM_LINUX
    pending_reply, stop_parked,
#endif
};

static void worker_boundary(tests::TTestContext& tests, const EWorkerBoundary boundary)
{
    using namespace services;
    using Event = modules::EExecutionEvent;
    SWorkerProbe probe{ tests };
    probe.block_owner = true;
    probe.invoke(Event::start);
    probe.invoke();
    TEST_EXPECT(tests, (probe.refused && !probe.owner.has_owner() && !probe.progress.ready && !probe.progress.work_pending));
    probe.block_owner = false;
    if (boundary == EWorkerBoundary::closed_retry)
    {
        probe.invoke(Event::admission_closed);
        probe.invoke();
        TEST_EXPECT(tests, (!probe.owner.has_owner() && probe.pods.empty()));
        probe.invoke(Event::prepare_shutdown);
        probe.finish();
        TEST_EXPECT(tests, (!probe.saw_failure && !probe.native_steps));
        return;
    }
    SchemaProcessRequest* request = probe.await_owner<SchemaProcessRequest>();
    if (!request) return;
    const std::int32_t slot = probe.owner.query_async_slot();
    SSchemaRequestId schema_id = request->request_id;
    TEST_EXPECT(tests, ((request->input_count == 1u) && (request->inputs.slots[0].kind == ESchemaInput::owned_document) &&
        (request->operation == schema::ESchemaAssembly::existing) && (request->output_kind == schema::ESchemaOutput::schema_document) &&
        !request->deadline.duration_ns));
    CLiveDocument declarations = std::move(request->inputs.slots[0].document);
    probe.owner = {};
    if ((boundary == EWorkerBoundary::declaration_failure) || (boundary == EWorkerBoundary::declaration_busy) ||
        (boundary == EWorkerBoundary::closed_busy) || (boundary == EWorkerBoundary::closed_accepted_busy) ||
        (boundary == EWorkerBoundary::closed_delivery_failure))
    {
        if (boundary == EWorkerBoundary::closed_accepted_busy)
        {
            probe.reply(slot, SchemaProcessAccepted{ schema_id });
        }
        if ((boundary != EWorkerBoundary::declaration_failure) && (boundary != EWorkerBoundary::declaration_busy))
        {
            probe.invoke(Event::admission_closed);
        }
        SchemaProcessResult failure;
        failure.request_id = schema_id;
        failure.status = ESchemaProcessStatus::busy;
        failure.failure.stage = ESchemaProcessStage::admission;
        if (boundary == EWorkerBoundary::declaration_failure) failure.status = ESchemaProcessStatus::allocation_failed;
        if (boundary == EWorkerBoundary::closed_delivery_failure) failure.status = ESchemaProcessStatus::delivery_failed;
        probe.reply(slot, failure);
        probe.finish();
        TEST_EXPECT(tests, ((probe.saw_failure == (boundary != EWorkerBoundary::closed_busy)) && !probe.native_steps));
        return;
    }
    if (boundary == EWorkerBoundary::stop_before_accepted)
    {
        probe.invoke(Event::stop);
        probe.invoke();
        TEST_EXPECT(tests, (probe.pods.empty() && !probe.progress.work_pending && !probe.progress.work_complete));
    }
    probe.reply(slot, SchemaProcessAccepted{ schema_id });
    if (boundary == EWorkerBoundary::stop_before_accepted)
    {
        SchemaProcessCancel cancel;
        TEST_EXPECT(tests, ((probe.take(cancel) == slot) && (cancel.request_id.value == schema_id.value)));
    }
    const CAssetId declaration{ 51u }, baked{ 52u };
    const CAssetAcquisitionId declaration_view{ 61u }, baked_view{ 62u };
    SSchemaOutputV1 output;
    output.kind = schema::ESchemaOutput::schema_document;
    const std::uint8_t opaque = 0;
    output.bytes = CByteConstView{ &opaque, 1u, 1u };
    probe.reply(slot, SchemaProcessResult{ schema_id, output.kind, { declaration, declaration_view, &output } });
    probe.release(declaration_view);
    if (boundary == EWorkerBoundary::stop_before_accepted)
    {
        probe.dispose(declaration);
        probe.finish();
        TEST_EXPECT(tests, (!probe.saw_failure && !probe.native_steps));
        return;
    }
    FacilityRegisterRequest registration;
    const std::int32_t registration_slot = probe.take(registration);
    TEST_EXPECT(tests, (!probe.progress.ready && !probe.native_steps && (registration.kind == schema::ESchemaOutput::runtime_data_block)));
    if (boundary == EWorkerBoundary::registration_failure)
    {
        probe.reply(registration_slot, FacilityRegisterResult{ registration.request, {}, EServiceStatus::invalid_request });
        probe.dispose(declaration);
        probe.finish();
        TEST_EXPECT(tests, (probe.saw_failure && !probe.native_steps));
        return;
    }
    if (boundary == EWorkerBoundary::closing_registration)
    {
        probe.invoke(Event::admission_closed);
        probe.reply(registration_slot, FacilityRegisterResult{ registration.request, {}, EServiceStatus::closing });
        probe.invoke(Event::prepare_shutdown);
        probe.dispose(declaration);
        probe.finish();
        TEST_EXPECT(tests, (!probe.saw_failure && !probe.native_steps));
        return;
    }
    const SFacilityRegistration installed{ 11u };
    probe.reply(registration_slot, FacilityRegisterResult{ registration.request, installed, EServiceStatus::success });
    TEST_EXPECT(tests, (probe.progress.ready && !probe.progress.work_pending && !probe.native_steps));
    if (boundary == EWorkerBoundary::before_activation)
    {
        probe.invoke(Event::stop);
        probe.withdraw();
        probe.dispose(declaration);
        probe.finish();
        TEST_EXPECT(tests, (!probe.saw_failure && !probe.native_steps));
        return;
    }
    probe.reply(0, FacilityActivated{ installed });
    auto admission = [&](const std::uint64_t completed, const std::uint64_t revision)
    {
        FacilityStatusRequest update;
        const std::int32_t status_slot = probe.take(update);
        SProviderStatus status;
        TEST_EXPECT(tests, (decode_status(update.status, status) && status.in_progress &&
            (status.completed_capture == completed) && (update.expected_revision == revision)));
        probe.reply(status_slot, FacilityStatusResult{ update.request, installed, revision, EServiceStatus::success });
    };
    admission(0u, 0u);
    if ((boundary == EWorkerBoundary::closed_failure) || (boundary == EWorkerBoundary::rejected_status) ||
        (boundary == EWorkerBoundary::rejected_withdrawal))
    {
        // A native query fails while the consumer initiates global closure. The
        // ordinary failure update is no longer admitted, before provider preparation.
        probe.fail_native = true;
        for (unsigned turn = 0u; (turn < 8u) && !probe.native_steps; ++turn) probe.invoke();
        TEST_EXPECT(tests, ((probe.native_steps == 1u) && probe.pods.empty()));
        if (boundary == EWorkerBoundary::rejected_status)
        {
            probe.reject_status = modules::ESubmission::transport_failed;
        }
        else probe.invoke(Event::admission_closed);
        probe.invoke();
        probe.invoke(Event::prepare_shutdown);
        probe.reject_withdrawal = boundary == EWorkerBoundary::rejected_withdrawal;
        probe.withdraw();
        probe.dispose(declaration);
        probe.finish();
        TEST_EXPECT(tests, (probe.saw_failure == (boundary != EWorkerBoundary::closed_failure)));
        return;
    }
#if MV_PLATFORM_LINUX
    if ((boundary == EWorkerBoundary::pending_reply) || (boundary == EWorkerBoundary::stop_parked))
    {
        probe.pending_reply = true;
        for (unsigned turn = 0u; (turn < 8u) && !probe.polls; ++turn) probe.invoke();
        const std::uint64_t delay = probe.progress.next_wake_ns;
        TEST_EXPECT(tests, ((delay == 1000000u) && !probe.progress.work_pending && (probe.polls == 2u)));
        if (boundary == EWorkerBoundary::stop_parked)
        {
            probe.invoke(Event::stop);
            TEST_EXPECT(tests, ((probe.closes == 1u) && (probe.progress.next_wake_ns == UINT64_MAX)));
            probe.withdraw();
            probe.dispose(declaration);
            probe.finish();
            TEST_EXPECT(tests, (!probe.saw_failure && (probe.closes == 1u) && (probe.polls == 2u)));
            return;
        }
        const std::uint64_t due = probe.now + delay;
        SDispatchedCommand command;
        command.contract = k_report_contract;
        command.command = refresh({ 5u }, { 72u });
        for (unsigned i = 0u; i < 3u; ++i)
        {
            probe.now += 100000u;
            ++command.command.request.value;
            probe.reply(0, ServiceCommand{ (70u + i), &command });
            TEST_EXPECT(tests, (probe.progress.work_pending && (probe.progress.next_wake_ns == (due - probe.now))));
            probe.now += 100000u;
            CompleteServiceRequest terminal;
            const std::int32_t completed = probe.take(terminal);
            TEST_EXPECT(tests, ((terminal.reply.status == EServiceStatus::busy) && !probe.progress.work_pending &&
                (probe.progress.next_wake_ns == (due - probe.now))));
            ProviderOperationResult retired;
            retired.status = EServiceStatus::success;
            probe.now += 100000u;
            probe.reply(completed, retired);
            TEST_EXPECT(tests, (!probe.progress.work_pending && (probe.progress.next_wake_ns == (due - probe.now))));
        }
        probe.now = due - 1u;
        probe.invoke();
        TEST_EXPECT(tests, ((probe.polls == 2u) && (probe.progress.next_wake_ns == 1u) && !probe.progress.work_pending));
        probe.now = due;
        ++command.command.request.value;
        probe.reply(0, ServiceCommand{ 80u, &command });
        TEST_EXPECT(tests, (probe.progress.work_pending && !probe.progress.next_wake_ns));
        probe.invoke();
        TEST_EXPECT(tests, ((probe.polls == 4u) && (probe.closes == 1u) && probe.progress.work_pending));
        CompleteServiceRequest terminal;
        const std::int32_t completed = probe.take(terminal);
        ProviderOperationResult retired;
        retired.status = EServiceStatus::success;
        probe.reply(completed, retired);
        for (unsigned turn = 0u; (turn < 8u) && (probe.polls == 4u); ++turn) probe.invoke();
        TEST_EXPECT(tests, ((probe.opens == 2u) && (probe.names == 1u) && probe.retained_display &&
            (probe.polls == 6u) && !probe.progress.work_pending && (probe.progress.next_wake_ns == delay)));
        probe.invoke(Event::prepare_shutdown);
        TEST_EXPECT(tests, ((probe.closes == 2u) && (probe.progress.next_wake_ns == UINT64_MAX)));
        probe.withdraw();
        probe.dispose(declaration);
        probe.finish();
        TEST_EXPECT(tests, (!probe.saw_failure && (probe.closes == 2u) && (probe.polls == 6u)));
        return;
    }
#endif
    if (boundary == EWorkerBoundary::during_authoring)
    {
        for (unsigned turn = 0u; (turn < 8u) && !probe.native_steps; ++turn) probe.invoke();
        probe.invoke(); // Set up the authored document after the final native observation.
        TEST_EXPECT(tests, (probe.native_steps == 1u));
        probe.invoke(Event::stop);
        probe.withdraw();
        probe.dispose(declaration);
        probe.finish();
        TEST_EXPECT(tests, !probe.saw_failure);
        return;
    }
    CBakedDocumentBlock bytes;
    auto compose = [&]() -> bool
    {
        request = probe.await_owner<SchemaProcessRequest>();
        if (!request) return false;
        schema_id = request->request_id;
        TEST_EXPECT(tests, ((request->operation == schema::ESchemaAssembly::compose_roles) && (request->input_count == 2u) &&
            (request->output_kind == schema::ESchemaOutput::runtime_data_block) && (request->types_source == 0) &&
            (request->data_source == 1) && (request->instances_source == 1) && !request->deadline.duration_ns &&
            (request->inputs.slots[0].asset == declaration) && (request->inputs.slots[0].kind == ESchemaInput::retained_document) &&
            (request->inputs.slots[1].kind == ESchemaInput::owned_document)));
        const schema::SSchemaAssemblyPlan plan{ request->operation, request->output_kind, 2u, { 0, 1, 1 } };
        const schema::SSchemaProcessSource inputs[3]{ { &declarations }, { &request->inputs.slots[1].document } };
        schema::SSchemaProcessingDiagnostic error;
        bytes = {};
        const bool processed = schema::process_schema(plan, inputs, request->limits, bytes, error);
        TEST_EXPECT(tests, processed);
        probe.owner = {};
        output.kind = schema::ESchemaOutput::runtime_data_block;
        output.bytes = bytes.buffer_bytes().const_view();
        return processed;
    };
    if (!compose()) return;
    if (boundary == EWorkerBoundary::schema_cancel)
    {
        probe.invoke(Event::stop);
        probe.withdraw();
        probe.invoke();
        TEST_EXPECT(tests, (probe.pods.empty() && !probe.progress.work_pending));
    }
    probe.reply(slot, SchemaProcessAccepted{ schema_id });
    if (boundary == EWorkerBoundary::schema_cancel)
    {
        SchemaProcessCancel cancel;
        TEST_EXPECT(tests, ((probe.take(cancel) == slot) && (cancel.request_id.value == schema_id.value)));
    }
    probe.reply(slot, SchemaProcessResult{ schema_id, output.kind, { baked, baked_view, &output } });
    if (boundary == EWorkerBoundary::validation)
    {
        probe.invoke(); // Bind the acquired buffer, retaining views across this turn.
        TEST_EXPECT(tests, (probe.progress.work_pending && !probe.owner.has_owner() && probe.pods.empty()));
        probe.invoke(Event::stop);
        probe.withdraw();
    }
    if ((boundary == EWorkerBoundary::schema_cancel) || (boundary == EWorkerBoundary::validation))
    {
        probe.release(baked_view);
        probe.dispose(baked);
        probe.dispose(declaration);
        probe.finish();
        TEST_EXPECT(tests, (!probe.saw_failure && (probe.native_steps == 1u)));
        return;
    }
    auto publish = [&](const std::uint64_t operation, const std::uint64_t revision, const EFacilityCompletion outcome)
    {
        probe.block_owner = true;
        for (unsigned turn = 0u; (turn < 100u) && !probe.refused; ++turn) probe.invoke();
        TEST_EXPECT(tests, (probe.refused && !probe.progress.work_pending && probe.pods.empty()));
        probe.block_owner = false;
        const auto* const publication = probe.await_owner<FacilityPublishRequest>();
        if (!publication) return;
        const std::int32_t publication_slot = probe.owner.query_async_slot();
        SProviderStatus status;
        TEST_EXPECT(tests, (decode_status(publication->status, status) && !status.in_progress &&
            (status.completed_capture == revision) && (status.last_update == ELastUpdate::succeeded) &&
            (publication->source == baked_view) && (publication->operation == operation) &&
            (publication->expected_revision == (revision - 1u)) && !publication->deadline.duration_ns));
        const auto id = publication->request;
        probe.owner = {};
        if (boundary == EWorkerBoundary::publication)
        {
            probe.invoke(Event::stop);
            probe.withdraw();
            TEST_EXPECT(tests, (!probe.progress.work_complete && probe.pods.empty()));
        }
        probe.reply(publication_slot, FacilityPublishResult{ id, installed, revision, EServiceStatus::success, outcome });
        probe.release(baked_view);
        probe.dispose(baked);
    };
    publish(0u, 1u, EFacilityCompletion::none);
    if ((boundary == EWorkerBoundary::consumer_cancel) || (boundary == EWorkerBoundary::closed_refresh))
    {
        SDispatchedCommand command;
        command.contract = k_report_contract;
        command.command = refresh({ 5u }, { 72u });
        probe.reply(0, ServiceCommand{ 70u, &command });
        probe.reply(0, ServiceRequestCancelled{ command.command.route, command.command.request });
        CompleteServiceRequest terminal;
        const std::int32_t completed_slot = probe.take(terminal);
        TEST_EXPECT(tests, ((terminal.reply.status == EServiceStatus::cancelled) && (probe.native_steps == 1u)));
        ProviderOperationResult retired;
        retired.status = EServiceStatus::success;
        probe.reply(completed_slot, retired);
        probe.invoke();
        TEST_EXPECT(tests, (!probe.progress.work_pending && probe.pods.empty()));
        command.command.request = { 73u };
        probe.reply(0, ServiceCommand{ 71u, &command });
        admission(1u, 1u);
        probe.restrict_host(true);
        probe.reply(0, ServiceRequestCancelled{ command.command.route, command.command.request });
        if (!compose()) return;
        probe.restrict_host(false);
        probe.reply(slot, SchemaProcessAccepted{ schema_id });
        if (boundary == EWorkerBoundary::closed_refresh)
        {
            probe.invoke(Event::admission_closed);
        }
        probe.reply(slot, SchemaProcessResult{ schema_id, output.kind, { baked, baked_view, &output } });
        publish(71u, 2u, EFacilityCompletion::abandoned);
        TEST_EXPECT(tests, (probe.native_steps == 2u));
        if (boundary == EWorkerBoundary::closed_refresh)
        {
            probe.invoke(Event::prepare_shutdown);
            probe.withdraw();
            probe.dispose(declaration);
            probe.finish();
            TEST_EXPECT(tests, !probe.saw_failure);
            return;
        }
        command.command.request = { 74u };
        probe.reply(0, ServiceCommand{ 72u, &command });
        admission(2u, 2u);
        if (!compose()) return;
        SchemaProcessResult allocation;
        allocation.request_id = schema_id;
        allocation.status = ESchemaProcessStatus::allocation_failed;
        probe.reply(slot, allocation);
        FacilityStatusRequest failed;
        const std::int32_t status_slot = probe.take(failed);
        SProviderStatus status;
        TEST_EXPECT(tests, (decode_status(failed.status, status) && !status.in_progress && (failed.expected_revision == 2u) &&
            (status.completed_capture == 3u) && (status.last_update == ELastUpdate::failed) &&
            (status.failure.stage == EStage::schema) && (status.failure.reason == EReason::allocation_failed)));
        probe.reply(status_slot, FacilityStatusResult{ failed.request, installed, 2u, EServiceStatus::success });
        const std::int32_t failure_slot = probe.take(terminal);
        TEST_EXPECT(tests, ((terminal.reply.status == EServiceStatus::native_failure) && (terminal.reply.request.value == 74u)));
        probe.reply(failure_slot, retired);
        probe.invoke(Event::stop);
        probe.withdraw();
    }
    probe.dispose(declaration);
    probe.finish();
    TEST_EXPECT(tests, !probe.saw_failure);
}

static void status_bytes(tests::TTestContext& tests)
{
    SProviderStatus input{ UINT64_C(0x8877665544332211),
        { EStage::capture, EReason::native_failure, EErrorDomain::hresult, 0x887a0001u }, ELastUpdate::failed, true };
    auto wire = encode_status(input);
    const std::uint8_t expected[]{ 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88,
        1, 0, 0x7a, 0x88, 2, 1, 1, 2, 1, 0, 0, 0 };
    TEST_EXPECT(tests, ((wire.count == 20u) && (std::memcmp(wire.bytes, expected, sizeof(expected)) == 0)));
    SProviderStatus observed;
    TEST_EXPECT(tests, decode_status(wire, observed));
    TEST_EXPECT(tests, ((observed.completed_capture == input.completed_capture) && observed.in_progress &&
        (observed.failure.native_error == input.failure.native_error)));
    for (unsigned i = 16u; i < 20u; ++i)
    {
        auto invalid = wire;
        invalid.bytes[i] = 2u;
        TEST_EXPECT(tests, !decode_status(invalid, observed));
    }
    for (const EErrorDomain domain : { EErrorDomain::xcb, EErrorDomain::x11, EErrorDomain::linux_errno })
    {
        input.failure.domain = domain;
        TEST_EXPECT(tests, (decode_status(encode_status(input), observed) && (observed.failure.domain == domain)));
    }
    wire.bytes[15] = 6u;
    TEST_EXPECT(tests, !decode_status(wire, observed));
    wire.count = 19u;
    TEST_EXPECT(tests, !decode_status(wire, observed));
    TEST_EXPECT(tests, decode_status(encode_status({}), observed));
    TEST_EXPECT(tests, (!observed.completed_capture && (observed.last_update == ELastUpdate::none)));
}

static void randr_contract(tests::TTestContext& tests)
{
    using Q = PlatformQueryKind;
    using S = PlatformSubjectKind;
    using I = PlatformNativeIdentityKind;
    constexpr SCaptureIdentity capture{ { 7u }, 9u };
    constexpr schema::SSpanReference absent{ -1, 0, 0u };
    platform::runtime::SReportCandidate candidate;
    PlatformReportHeader& h = candidate.header;
    h.kind = PlatformReportKind::platform_report;
    h.schema_version = k_report_version;
    h.platform = PlatformBackend::linux_x11;
    h.query_profile = PlatformQueryProfile::linux_x11_randr_v1;
    h.clock = PlatformClock::system_awake_ns;
    h.visibility_scope = PlatformVisibilityScope::calling_session;
    h.platform_instance = capture.platform_instance.value;
    h.capture_id = capture.capture_id;
    h.capture_attempts = 1u;
    h.native_limits = k_native_limits;
    h.schema_limits = schema_limits({});
    h.discovery = PlatformDiscovery::captured;
    h.coverage = PlatformCoverage::limited;
    const auto query = [&](const Q kind, const S subject = S::report, const std::uint32_t id = 0u,
        const std::uint32_t count = 0u) noexcept
    {
        PlatformQueryResult row{};
        row.kind = kind;
        row.subject_kind = subject;
        row.subject_id = id;
        row.api = PlatformQueryApi::x11_randr;
        row.id = ++h.queries.count;
        row.status = PlatformQueryStatus::success;
        row.call_count = row.attempts = 1u;
        row.returned_count = count;
        row.diagnostic = { -1 };
        ++h.native_calls;
        TEST_EXPECT(tests, candidate.queries.push_back(row));
        return row.id;
    };
    const auto expect = [&](const EReason reason)
    {
        CBakedDocumentBlock complete;
        schema::CBakedDataBlock block;
        schema::SDataBlockDiagnostic storage;
        TEST_EXPECT(tests, (tests::compose_report(candidate, complete) && block.adopt_local(std::move(complete), storage)));
        TEST_EXPECT(tests, (validate_report(block, capture, {}).reason == reason));
    };
    h.inventory_query_id = query(Q::inventory);
    h.consistency_query_id = query(Q::consistency_check);
    h.discovery = PlatformDiscovery::unsupported;
    h.adapters = h.sources = h.displays = h.paths = h.mode_catalogues = h.monitors = absent;
    candidate.queries[0].status = PlatformQueryStatus::unsupported;
    candidate.queries[0].reason = PlatformQueryReason::api_not_supported;
    candidate.queries[1].status = PlatformQueryStatus::blocked;
    candidate.queries[1].reason = PlatformQueryReason::dependency_missing;
    candidate.queries[1].blocked_by_query_id = h.inventory_query_id;
    candidate.queries[1].call_count = candidate.queries[1].attempts = 0u;
    --h.native_calls;
    expect(EReason::none);
    candidate.queries[0].native_flags = candidate.queries[1].native_flags = randr_version(1u, 6u);
    expect(EReason::invalid_data);
    h.discovery = PlatformDiscovery::captured;
    h.adapters = h.sources = h.displays = h.paths = h.mode_catalogues = h.monitors = {};
    candidate.queries[0].status = candidate.queries[1].status = PlatformQueryStatus::success;
    candidate.queries[0].reason = candidate.queries[1].reason = PlatformQueryReason::none;
    candidate.queries[1].blocked_by_query_id = 0u;
    candidate.queries[1].call_count = candidate.queries[1].attempts = 1u;
    ++h.native_calls;
    h.provider_query_id = query(Q::provider_inventory);
    h.monitor_query_id = query(Q::logical_monitors);
    h.primary_query_id = query(Q::primary_output);
    expect(EReason::none);
    for (const unsigned minor : { 2u, 3u, 4u, 7u })
    {
        candidate.queries[0].native_flags = candidate.queries[1].native_flags = randr_version(1u, minor);
        expect(EReason::invalid_data);
    }
    candidate.queries[0].native_flags = candidate.queries[1].native_flags = randr_version(1u, 6u);
    h.query_profile = PlatformQueryProfile::windows_desktop_discovery_v1;
    expect(EReason::invalid_data);
    h.query_profile = PlatformQueryProfile::linux_x11_randr_v1;
    candidate.queries[2].status = PlatformQueryStatus::failed;
    candidate.queries[2].reason = PlatformQueryReason::native_failure;
    candidate.queries[2].error_domain = PlatformErrorDomain::x11;
    candidate.queries[2].native_error = 2u;
    expect(EReason::invalid_data);
    h.adapters = absent;
    expect(EReason::none);

    const auto xid = [&](const I kind, const std::uint32_t query_id)
    {
        PlatformNativeIdentity row{};
        row.id = ++h.native_identities.count;
        row.kind = kind;
        row.query_id = query_id;
        row.text = { -1 };
        row.bytes = absent;
        row.address.xid = row.id + 100u;
        identity_permissions(row);
        TEST_EXPECT(tests, candidate.identities.push_back(row));
        return schema::SSpanReference{ 1, static_cast<std::int32_t>(row.id - 1u), 1u };
    };
    PlatformDisplaySource source{};
    source.id = 1u;
    source.active = source.desktop_attached = PlatformTruth::yes;
    source.topology_query_id = source.desktop.query_id = query(Q::source_identity, S::source, 1u);
    source.identities = xid(I::randr_crtc, source.topology_query_id);
    source.desktop.rectangle = { -1920, 0, 1920u, 1080u };
    source.desktop.applicable_fields = source.desktop.expected_fields = source.desktop.known_fields = PlatformDesktopFields::rectangle;
    source.transform.query_id = query(Q::source_transform, S::source, 1u);
    source.transform.reflect_x = source.transform.reflect_y = PlatformTruth::no;
    source.transform.m00 = source.transform.m11 = source.transform.m22 = 65536;
    TEST_EXPECT(tests, candidate.sources.push_back(source));
    h.sources = h.paths = h.monitors = { 1, 0, 1u };
    h.displays = h.mode_catalogues = { 1, 0, 2u };
    PlatformLogicalMonitor monitor{};
    monitor.id = 1u;
    monitor.query_id = h.monitor_query_id;
    monitor.primary = monitor.automatic = PlatformTruth::yes;
    monitor.members = { 1, 0, 1u };
    monitor.rectangle = source.desktop.rectangle;
    candidate.queries[3].returned_count = 1u;
    TEST_EXPECT(tests, candidate.monitors.push_back(monitor));
    TEST_EXPECT(tests, candidate.members.push_back({ 1u }));

    PlatformDisplayModeValue mode{};
    mode.extent = { 1920u, 1080u };
    mode.scan = { PlatformScan::progressive, 0u };
    PlatformDisplayPath path{};
    path.id = path.source_id = path.display_id = 1u;
    path.query_id = path.signal.query_id = source.topology_query_id;
    path.signal.extent = mode.extent;
    path.signal.scan = mode.scan;
    path.signal.rotation = { PlatformRotation::identity, 1u };
    path.signal.timing = PlatformTiming::derived;
    path.signal.physical_refresh = { PlatformRefreshPrecision::rational, 60000u, 1001u };
    path.signal.applicable_fields = path.signal.expected_fields = path.signal.known_fields =
        PlatformSignalFields::extent | PlatformSignalFields::scan | PlatformSignalFields::rotation | PlatformSignalFields::physical_refresh;
    TEST_EXPECT(tests, candidate.paths.push_back(path));
    TPodVector<PlatformDisplayModeValue> values;
    for (std::uint32_t id = 1u; id <= 2u; ++id)
    {
        PlatformDisplay display{};
        display.id = id;
        display.available = PlatformTruth::yes;
        display.active = display.primary = (id == 1u) ? PlatformTruth::yes : PlatformTruth::no;
        display.label_query_id = display.state_query_id = query(Q::display_identity, S::display, id, 4u);
        display.identities = xid(I::randr_output, display.state_query_id);
        display.properties_query_id = display.connection_query_id = query(Q::output_properties, S::display, id);
        TEST_EXPECT(tests, candidate.displays.push_back(display));
        PlatformModeCatalogue list{};
        list.id = list.display_id = id;
        list.query_id = display.state_query_id;
        list.scope = PlatformModeScope::display;
        list.identities = absent;
        list.applicable_fields = list.expected_fields = randr_mode_fields;
        list.active_ordinal = (id == 1u) ? 1u : 0u;
        list.modes = { 1, static_cast<std::int32_t>(candidate.modes.size()), 4u };
        list.preferred = { 1, static_cast<std::int32_t>(candidate.preferred.size()), 2u };
        TEST_EXPECT(tests, candidate.preferred.push_back({ 1u }));
        TEST_EXPECT(tests, candidate.preferred.push_back({ 4u }));
        TEST_EXPECT(tests, candidate.catalogues.push_back(list));
        for (const PlatformTiming timing : { PlatformTiming::derived, PlatformTiming::unusable,
            PlatformTiming::absent, PlatformTiming::derived })
        {
            mode.timing = timing;
            mode.known_fields = PlatformModeFields::extent | PlatformModeFields::scan;
            mode.refresh = {};
            if (timing == PlatformTiming::derived)
            {
                mode.known_fields |= PlatformModeFields::refresh;
                mode.refresh = path.signal.physical_refresh;
            }
            TEST_EXPECT(tests, candidate.modes.push_back(mode));
        }
    }
    TEST_EXPECT(tests, candidate.compact_list(0u, values));
    TEST_EXPECT(tests, candidate.compact_list(1u, values));
    candidate.modes = std::move(values);
    PlatformModeCatalogue& list = candidate.catalogues[0];
    TEST_EXPECT(tests, ((candidate.modes.size() == 3u) && (candidate.preferred.size() == 2u) &&
        (list.modes.first == candidate.catalogues[1].modes.first) && (list.active_ordinal == 3u) &&
        (candidate.preferred[0].ordinal == 3u) && (candidate.preferred[1].ordinal == 3u)));
    TEST_EXPECT(tests, ((candidate.modes[0].timing == PlatformTiming::absent) &&
        (candidate.modes[1].timing == PlatformTiming::unusable) &&
        !(mode_expected(list, candidate.modes[0]) & PlatformModeFields::refresh) &&
        (mode_expected(list, candidate.modes[1]) & PlatformModeFields::refresh)));
    expect(EReason::none);
    candidate.paths[0].signal.rotation.native_code = 2u;
    expect(EReason::invalid_data);
    candidate.paths[0].signal.rotation.native_code = 1u;
    candidate.modes[2].scan.native_code = candidate.paths[0].signal.scan.native_code = 16u;
    expect(EReason::invalid_data);
    candidate.modes[2].scan.native_code = candidate.paths[0].signal.scan.native_code = 0u;
    candidate.displays[0].millimetres.width = 508u;
    candidate.displays[0].estimated_millidpi.width = 96000u;
    expect(EReason::none);
    ++candidate.displays[0].estimated_millidpi.width;
    expect(EReason::invalid_data);
    --candidate.displays[0].estimated_millidpi.width;

    monitor.id = 2u;
    monitor.members = {};
    TEST_EXPECT(tests, candidate.monitors.push_back(monitor));
    ++candidate.queries[3].returned_count;
    ++h.monitors.count;
    expect(EReason::invalid_data);
    candidate.monitors[1].primary = PlatformTruth::no;
    expect(EReason::none);
    candidate.members[0].display_id = 3u;
    expect(EReason::invalid_data);
    candidate.members[0].display_id = 1u;
    list.expected_fields &= ~PlatformModeFields::refresh;
    expect(EReason::invalid_data);
    list.expected_fields = randr_mode_fields;
    list.active_ordinal = 2u;
    expect(EReason::invalid_data);
    list.active_ordinal = 3u;
    candidate.preferred[0].ordinal = 4u;
    expect(EReason::invalid_data);
    candidate.preferred[0].ordinal = 3u;
    candidate.identities[0].permitted_uses |= PlatformIdentityUses::historical;
    expect(EReason::invalid_data);
    identity_permissions(candidate.identities[0]);
    candidate.identities[0].address.connector = 1u;
    expect(EReason::invalid_data);
    candidate.identities[0].address.connector = 0u;
    candidate.sources[0].desktop.applicable_fields = 0u;
    expect(EReason::invalid_data);
    candidate.sources[0].desktop.applicable_fields = PlatformDesktopFields::rectangle;
    candidate.modes[2].timing = PlatformTiming::unusable;
    expect(EReason::invalid_data);
    candidate.modes[2].timing = PlatformTiming::derived;
    expect(EReason::none);

    PlatformSignalState& signal = candidate.paths[0].signal;
    signal.physical_refresh = {};
    signal.known_fields &= ~PlatformSignalFields::physical_refresh;
    signal.timing = PlatformTiming::absent;
    list.active_ordinal = 1u;
    expect(EReason::invalid_data);
    signal.expected_fields &= ~PlatformSignalFields::physical_refresh;
    expect(EReason::none);
    list.active_ordinal = 2u;
    expect(EReason::invalid_data);
    signal.timing = PlatformTiming::unusable;
    expect(EReason::invalid_data);
    signal.expected_fields |= PlatformSignalFields::physical_refresh;
    expect(EReason::none);

    // Loss of the catalogue must leave independent active timing evidence.
    list.query_id = query(Q::mode_catalogue, S::display, 1u);
    PlatformQueryResult& failure = candidate.queries[list.query_id - 1u];
    failure.status = PlatformQueryStatus::failed;
    failure.reason = PlatformQueryReason::native_failure;
    list.active_ordinal = 0u;
    list.modes = list.preferred = absent;
    candidate.catalogues[1].preferred.first = 0;
    TEST_EXPECT(tests, candidate.preferred.resize(1u));
    expect(EReason::none);
    signal.expected_fields &= ~PlatformSignalFields::physical_refresh;
    expect(EReason::invalid_data);
    signal.timing = PlatformTiming::absent;
    expect(EReason::none);

    // Restore successful queries. Missing required rates alone prevent
    // complete coverage, including on an inactive output's shared list.
    candidate.queries[2] = candidate.queries[3];
    candidate.queries[2].id = h.provider_query_id;
    candidate.queries[2].kind = Q::provider_inventory;
    candidate.queries[2].returned_count = 0u;
    h.adapters = {};
    failure.status = PlatformQueryStatus::success;
    failure.reason = PlatformQueryReason::none;
    failure.returned_count = 4u;
    list.active_ordinal = 1u;
    list.modes = candidate.catalogues[1].modes;
    list.preferred = {};
    h.coverage = PlatformCoverage::complete;
    expect(EReason::invalid_data);
    candidate.modes[1].timing = PlatformTiming::absent;
    candidate.modes[1].extent.width = 1921u;
    expect(EReason::none);

    PlatformAdapter adapter{};
    adapter.id = 1u;
    adapter.discovery_query_id = h.provider_query_id;
    adapter.label_query_id = query(Q::adapter_description, S::adapter, 1u);
    adapter.identities = xid(I::randr_provider, adapter.label_query_id);
    const std::uint32_t open = query(Q::device_identity, S::adapter, 1u, 1u);
    candidate.queries[open - 1u].api = PlatformQueryApi::x11_dri3;
    const std::uint32_t nodes = query(Q::device_identity, S::adapter, 1u, 2u);
    candidate.queries[nodes - 1u].api = PlatformQueryApi::linux_sysfs;
    PlatformNativeIdentity primary{};
    primary.id = ++h.native_identities.count;
    primary.kind = I::drm_primary;
    primary.bytes = absent;
    primary.text = { -1 };
    primary.address.major_number = 226u;
    primary.query_id = nodes;
    identity_permissions(primary);
    TEST_EXPECT(tests, candidate.identities.push_back(primary));
    ++adapter.identities.count;
    PlatformNativeIdentity pci{};
    pci.id = ++h.native_identities.count;
    pci.kind = I::pci_address;
    pci.bytes = absent;
    pci.text = { -1 };
    pci.address = { 0u, 0u, 0u, 1u, 2u, 3u, 0u, 0u };
    pci.query_id = nodes;
    identity_permissions(pci);
    TEST_EXPECT(tests, candidate.identities.push_back(pci));
    ++adapter.identities.count;
    TEST_EXPECT(tests, candidate.adapters.push_back(adapter));
    h.adapters = { 1, 0, 1u };
    candidate.queries[2].returned_count = 1u;
    expect(EReason::none);
    candidate.queries[open - 1u].status = PlatformQueryStatus::failed;
    candidate.queries[open - 1u].returned_count = 0u;
    h.coverage = PlatformCoverage::limited;
    expect(EReason::invalid_data);
    candidate.queries[open - 1u].status = PlatformQueryStatus::success;
    candidate.queries[open - 1u].returned_count = 1u;
    h.coverage = PlatformCoverage::complete;
    candidate.identities[primary.id - 1u].permitted_uses |= PlatformIdentityUses::historical;
    expect(EReason::invalid_data);
    candidate.identities[primary.id - 1u] = primary;
    candidate.identities[pci.id - 1u].address.function_number = 8u;
    expect(EReason::invalid_data);
    candidate.identities[pci.id - 1u] = pci;
    candidate.identities[pci.id - 1u].query_id = adapter.label_query_id;
    expect(EReason::invalid_data);
    candidate.identities[pci.id - 1u] = pci;
    candidate.queries[2].returned_count = 2u;
    TEST_EXPECT(tests, (collection_coverage(candidate.queries[2], h.adapters.count) == ECollectionCoverage::partial));
    expect(EReason::invalid_data);
    h.coverage = PlatformCoverage::limited;
    expect(EReason::none);
}

static void shared_mode_values(tests::TTestContext& tests)
{
    platform::runtime::SReportCandidate candidate;
    for (unsigned i = 0u; i < 4u; ++i)
    {
        PlatformModeCatalogue row{};
        row.scope = (i == 3u) ? PlatformModeScope::source : PlatformModeScope::native_output;
        row.modes = { 1, static_cast<std::int32_t>(candidate.modes.size()), 3u };
        TEST_EXPECT(tests, candidate.catalogues.push_back(row));
        for (const unsigned width : { 80u, (i == 2u) ? 60u : 40u, 80u })
        {
            PlatformDisplayModeValue mode{};
            mode.known_fields = PlatformModeFields::extent;
            mode.extent = { width, 30u };
            TEST_EXPECT(tests, candidate.modes.push_back(mode));
        }
    }
    TPodVector<PlatformDisplayModeValue> values;
    for (unsigned i = 0u; i < 4u; ++i)
    {
        TEST_EXPECT(tests, candidate.compact_list(i, values));
        TEST_EXPECT(tests, (candidate.catalogues[i].modes.count == 2u));
    }
    TEST_EXPECT(tests, ((values.size() == 6u) && (candidate.catalogues[1].modes.first == 0) &&
        (candidate.catalogues[2].modes.first == 2) && (candidate.catalogues[3].modes.first == 4)));
}

static void authoring_cases(tests::TTestContext& tests, platform::runtime::SReportCandidate& candidate)
{
    CLiveDocument declarations;
    schema::CResolvedTypes types;
    schema::SDiagnostic resolution;
    TEST_EXPECT(tests, (document_parser::parse(schema_source(), declarations).accepted() && types.resolve(declarations, resolution)));
    const auto author = [&]()
    {
        platform::runtime::CReportAuthor writer;
        if (!writer.begin(candidate, types)) return false;
        while (!writer.finished())
        {
            if (!writer.append_batch(candidate, types))
            {
                return false;
            }
        }
        return writer.take().is_ready();
    };
    candidate.queries[1].diagnostic = {};
    PlatformQueryResult extra = candidate.queries[1];
    extra.diagnostic = { static_cast<std::int32_t>(candidate.text.append("retained text")) };
    TEST_EXPECT(tests, (extra.diagnostic.string_value_id > 0));
    for (unsigned i = 2u; i < 9u; ++i)
    {
        TEST_EXPECT(tests, candidate.queries.push_back(extra));
    }
    candidate.header.queries = { 777, 0, 9u };
    {
        tests::TAllocationFailureFixture requests;
        memory::CMemoryAllocator allocator{ &requests, &tests::allocate_with_failure, &tests::deallocate_test_memory };
        memory::CMemoryContext context{ allocator };
        tests::TMemoryContextScope scope{ &context };
        TEST_EXPECT(tests, (author() && context.is_attribution_empty()));
        const std::size_t count = requests.attempts;
        TEST_EXPECT(tests, (count > 0u));
        for (std::size_t index = 0u; index < count; ++index)
        {
            requests = {};
            requests.fail_on = index;
            TEST_EXPECT(tests, (!author() && requests.failed && context.is_attribution_empty()));
        }
    }

    CBakedDocumentBlock bytes;
    schema::CBakedDataBlock block;
    schema::SDataBlockDiagnostic storage;
    schema::CDataBlockView view;
    schema::SDataOperationDiagnostic diagnostic;
    TEST_EXPECT(tests, (tests::compose_report(candidate, bytes) && block.adopt_local(std::move(bytes), storage) &&
        view.bind(block, {}, diagnostic)));
    if (!view.is_ready()) return;
    schema::CDataValueView header, field, row;
    schema::SDataRangeView range;
    schema::SDataTextView text;
    TEST_EXPECT(tests, view.value(view.find_instance(CStringView{ "PlatformReportHeader" }, CStringView{ "report" }), 0u, header));
    TEST_EXPECT(tests, (view.member(header, CStringView{ "adapters" }, field) && view.span(field, range) && range.absent));
    TEST_EXPECT(tests, (view.member(header, CStringView{ "native_identities" }, field) && view.span(field, range) &&
        !range.absent && !range.count));
    TEST_EXPECT(tests, (view.member(header, CStringView{ "queries" }, field) && view.span(field, range) &&
        !range.absent && !range.first && (range.count == 9u)));
    TEST_EXPECT(tests, (view.element(range, 0u, row) && view.member(row, CStringView{ "diagnostic" }, field) &&
        view.text(field, text) && text.absent));
    TEST_EXPECT(tests, (view.element(range, 1u, row) && view.member(row, CStringView{ "diagnostic" }, field) &&
        view.text(field, text) && !text.absent && !text.stored_text.length()));
    TEST_EXPECT(tests, (view.element(range, 8u, row) && view.member(row, CStringView{ "diagnostic" }, field) &&
        view.text(field, text) && !text.absent && (text.stored_text == CStringView{ "retained text" })));
    candidate.queries[1].diagnostic = { INT32_MAX };
    TEST_EXPECT(tests, !author());
    candidate.queries[1].diagnostic = {};
    candidate.queries[1].kind = static_cast<PlatformQueryKind>(777u);
    TEST_EXPECT(tests, !author());
}

static void malformed(tests::TTestContext& tests)
{
    constexpr SCaptureIdentity identity{ { 7u }, 9u };
    for (unsigned which = 0u; which < 10u; ++which)
    {
        platform::runtime::SReportCandidate candidate;
        TEST_EXPECT(tests, limitation(candidate, 20u));
        PlatformReportHeader& h = candidate.header;
        h.kind = PlatformReportKind::platform_report;
        h.schema_version = k_report_version;
        h.clock = PlatformClock::system_awake_ns;
        h.visibility_scope = PlatformVisibilityScope::calling_session;
        h.platform_instance = identity.platform_instance.value;
        h.capture_id = identity.capture_id;
        h.capture_begin_ns = 10u;
        h.capture_attempts = h.native_calls = 1u;
        h.native_limits = k_native_limits;
        h.schema_limits = schema_limits({});
        switch (which)
        {
            case 0u:
            {
                break;
            }
            case 1u:
            {
                --h.native_limits.modes_per_scope;
                break;
            }
            case 2u:
            {
                ++h.schema_limits.result_bytes;
                break;
            }
            case 3u:
            {
                h.capture_end_ns = 0u;
                break;
            }
            case 4u:
            {
                h.coverage = PlatformCoverage::complete;
                break;
            }
            case 5u:
            {
                candidate.queries[1].blocked_by_query_id = 2u;
                break;
            }
            case 6u:
            {
                candidate.queries[1].id = 1u;
                break;
            }
            case 7u:
            {
                candidate.queries[0].native_error = 87u;
                break;
            }
            case 8u:
            {
                ++h.native_calls;
                break;
            }
            case 9u:
            {
                h.adapters = {};
                break;
            }
        }
        CBakedDocumentBlock complete;
        schema::CBakedDataBlock block;
        schema::SDataBlockDiagnostic storage;
        TEST_EXPECT(tests, (tests::compose_report(candidate, complete) && block.adopt_local(std::move(complete), storage)));
        TEST_EXPECT(tests, (validate_report(block, identity, {}).reason == (which ? EReason::invalid_data : EReason::none)));
        if (!which)
        {
            TEST_EXPECT(tests, (validate_report(block, { identity.platform_instance, (identity.capture_id + 1u) }, {}).reason == EReason::invalid_data));
            TEST_EXPECT(tests, (validate_report(block, { { identity.platform_instance.value + 1u }, identity.capture_id }, {}).reason == EReason::invalid_data));
            const CByteConstView canonical = schema_source();
            std::string obsolete(reinterpret_cast<const char*>(canonical.data()), canonical.size());
            const auto field = obsolete.find("\"native_limits\"");
            TEST_EXPECT(tests, (field != std::string::npos));
            if (field == std::string::npos) return;
            obsolete.replace(field, sizeof("\"native_limits\"") - 1u, "\"limits\"");
            const CByteConstView old_source{ reinterpret_cast<const std::uint8_t*>(obsolete.data()), obsolete.size(), 1u };
            const bool encoded = tests::compose_report(candidate, complete, old_source);
            block.clear();
            TEST_EXPECT(tests, (encoded && block.adopt_local(std::move(complete), storage)));
            TEST_EXPECT(tests, (validate_report(block, identity, {}).reason == EReason::invalid_data));
            authoring_cases(tests, candidate);
        }
    }
}

static void fact_provenance(tests::TTestContext& tests)
{
    using Q = PlatformQueryKind;
    using A = PlatformQueryApi;
    using S = PlatformSubjectKind;
    using I = PlatformNativeIdentityKind;
    constexpr SCaptureIdentity capture{ { 7u }, 1u };
    platform::runtime::SReportCandidate candidate;
    PlatformReportHeader& h = candidate.header;
    h.kind = PlatformReportKind::platform_report;
    h.schema_version = k_report_version;
    h.monitors = { -1, 0, 0u };
    h.platform = PlatformBackend::windows;
    h.query_profile = PlatformQueryProfile::windows_desktop_discovery_v1;
    h.clock = PlatformClock::system_awake_ns;
    h.visibility_scope = PlatformVisibilityScope::calling_session;
    h.capture_id = capture.capture_id;
    h.platform_instance = capture.platform_instance.value;
    h.discovery = PlatformDiscovery::captured;
    h.coverage = PlatformCoverage::limited;
    h.capture_attempts = 1u;
    h.native_limits = k_native_limits;
    h.schema_limits = schema_limits({});
    const auto query = [&](const Q kind, const A api, const S subject, const std::uint32_t subject_id)
    {
        PlatformQueryResult q{};
        q.id = ++h.native_calls;
        q.kind = kind;
        q.api = api;
        q.subject_kind = subject;
        q.subject_id = subject_id;
        q.status = PlatformQueryStatus::success;
        q.attempts = q.call_count = q.returned_count = 1u;
        q.diagnostic = { -1 };
        if (api == A::windows_ccd) q.native_flags = 0x51u;
        TEST_EXPECT(tests, candidate.queries.push_back(q));
        return q.id;
    };
    h.inventory_query_id = query(Q::inventory, A::windows_ccd, S::report, 0u);
    h.consistency_query_id = query(Q::consistency_check, A::windows_ccd, S::report, 0u);
    const std::uint32_t annotation = query(Q::desktop_annotation, A::windows_gdi_devices, S::report, 0u);
    const std::uint32_t inventory = query(Q::adapter_output_inventory, A::windows_dxgi, S::report, 0u);
    const std::uint32_t settings = query(Q::current_desktop_settings, A::windows_gdi_settings, S::source, 1u);
    const std::uint32_t adapter_label = query(Q::adapter_description, A::windows_dxgi, S::adapter, 1u);
    const std::uint32_t display_label = query(Q::display_identity, A::windows_display_device_info, S::display, 1u);
    const std::uint32_t other_label = query(Q::adapter_description, A::windows_dxgi, S::adapter, 2u);
    if (candidate.queries.size() != h.native_calls) return;
    h.queries = { 1, 0, h.native_calls };
    h.native_identities = { 1, 0, 3u };
    h.adapters = { 1, 0, 2u };
    h.sources = h.displays = h.paths = { 1, 0, 1u };
    const schema::SSpanReference absent{ -1, 0, 0u };
    const std::int32_t label = static_cast<std::int32_t>(candidate.text.append("Observed label"));
    TEST_EXPECT(tests, (label > 0));
    TEST_EXPECT(tests, candidate.bytes.push_back_zeroed(32u));
    TEST_EXPECT(tests, candidate.identities.push_back({ 1u, I::windows_adapter_luid, h.inventory_query_id, { 1, 0, 8u }, { -1 } }));
    TEST_EXPECT(tests, candidate.identities.push_back({ 2u, I::windows_ccd_source, h.inventory_query_id, { 1, 8, 12u }, { -1 } }));
    TEST_EXPECT(tests, candidate.identities.push_back({ 3u, I::windows_ccd_target, h.inventory_query_id, { 1, 20, 12u }, { -1 } }));
    TEST_EXPECT(tests, candidate.adapters.push_back({ 1u, { label }, adapter_label, { 1, 0, 1u }, h.inventory_query_id }));
    TEST_EXPECT(tests, candidate.adapters.push_back({ 2u, { -1 }, other_label, absent, inventory }));
    for (std::size_t i = 0u; i < candidate.identities.size(); ++i)
    {
        platform::reports::identity_permissions(candidate.identities[i]);
    }
    PlatformDisplaySource source{};
    source.desktop.applicable_fields = platform::reports::windows::desktop_fields;
    source.desktop.expected_fields = platform::reports::windows::desktop_expected(0u);
    source.current_settings.applicable_fields = source.current_settings.expected_fields = platform::reports::windows::settings_fields;
    source.id = source.adapter_id = 1u;
    source.active = PlatformTruth::yes;
    source.primary = PlatformTruth::no;
    source.identities = { 1, 1, 1u };
    source.desktop.query_id = source.topology_query_id = h.inventory_query_id;
    source.annotation_query_id = annotation;
    source.current_settings.query_id = settings;
    source.current_settings.known_fields = PlatformDesktopFields::depth;
    source.current_settings.bits_per_pixel = 32u;
    TEST_EXPECT(tests, candidate.sources.push_back(source));
    PlatformDisplay display{};
    display.id = display.adapter_id = 1u;
    display.label = { label };
    display.label_query_id = display_label;
    display.active = display.available = PlatformTruth::yes;
    display.identities = { 1, 2, 1u };
    display.state_query_id = display.connection_query_id = h.inventory_query_id;
    TEST_EXPECT(tests, candidate.displays.push_back(display));
    PlatformDisplayPath path{};
    path.image_supplied = PlatformTruth::no;
    path.signal.applicable_fields = path.signal.expected_fields = platform::reports::windows::signal_fields;
    path.id = path.source_id = path.display_id = 1u;
    path.query_id = path.signal.query_id = path.desktop_image.query_id = h.inventory_query_id;
    TEST_EXPECT(tests, candidate.paths.push_back(path));
    if ((candidate.adapters.size() != 2u) || !candidate.sources.size() || !candidate.displays.size() ||
        (candidate.identities.size() != 3u))
    {
        return;
    }
    const auto expect = [&](const EReason reason)
    {
        CBakedDocumentBlock complete;
        schema::CBakedDataBlock block;
        schema::SDataBlockDiagnostic storage;
        TEST_EXPECT(tests, (tests::compose_report(candidate, complete) && block.adopt_local(std::move(complete), storage)));
        const SFailure result = validate_report(block, capture, {});
        TEST_EXPECT(tests, (result.reason == reason));
        TEST_EXPECT(tests, (result.stage == ((reason == EReason::none) ? EStage::none : EStage::validation)));
    };
    // One known setting, one known-false annotation, and two observed labels.
    expect(EReason::none);
    candidate.sources[0].current_settings.expected_fields &= ~PlatformDesktopFields::refresh;
    expect(EReason::invalid_data);
    candidate.sources[0].current_settings.expected_fields = windows::settings_fields;
    candidate.paths[0].native_flags |= 0x10u;
    expect(EReason::invalid_data);
    candidate.paths[0].native_flags = 0u;
    PlatformQueryResult& current = candidate.queries[settings - 1u];
    current.status = PlatformQueryStatus::failed;
    current.reason = PlatformQueryReason::native_failure;
    current.error_domain = PlatformErrorDomain::win32;
    current.native_error = 31u;
    current.returned_count = 0u;
    expect(EReason::invalid_data);
    candidate.sources[0].current_settings = source.current_settings;
    candidate.sources[0].current_settings.known_fields = candidate.sources[0].current_settings.bits_per_pixel = 0u;
    candidate.sources[0].current_settings.query_id = settings;
    expect(EReason::none);

    PlatformQueryResult& annotations = candidate.queries[annotation - 1u];
    annotations.status = PlatformQueryStatus::blocked;
    annotations.reason = PlatformQueryReason::dependency_missing;
    annotations.blocked_by_query_id = settings;
    annotations.attempts = annotations.call_count = annotations.returned_count = 0u;
    --h.native_calls;
    expect(EReason::invalid_data);
    candidate.sources[0].primary = PlatformTruth::unknown;
    expect(EReason::none);
    candidate.sources[0].desktop_attached = PlatformTruth::yes;
    expect(EReason::invalid_data);
    candidate.sources[0].desktop_attached = PlatformTruth::unknown;

    candidate.adapters[0].label_query_id = other_label;
    expect(EReason::invalid_data);
    candidate.adapters[0].label_query_id = adapter_label;
    PlatformQueryResult& description = candidate.queries[adapter_label - 1u];
    description.status = PlatformQueryStatus::failed;
    description.reason = PlatformQueryReason::native_failure;
    description.returned_count = 0u;
    expect(EReason::invalid_data);
    candidate.adapters[0].label = { -1 };
    expect(EReason::none);
    PlatformQueryResult& name = candidate.queries[display_label - 1u];
    name.status = PlatformQueryStatus::blocked;
    name.reason = PlatformQueryReason::dependency_missing;
    name.blocked_by_query_id = adapter_label;
    name.attempts = name.call_count = name.returned_count = 0u;
    --h.native_calls;
    expect(EReason::invalid_data);
    candidate.displays[0].label = { -1 };
    expect(EReason::none);
    candidate.identities[0].query_id = other_label;
    expect(EReason::invalid_data);
    candidate.identities[0].query_id = h.inventory_query_id;
    candidate.adapters[1].discovery_query_id = h.consistency_query_id;
    expect(EReason::invalid_data);
}

}   //  namespace



#if MV_PLATFORM_WINDOWS
void run_platform_report_windows_tests(tests::TTestContext& tests);
#elif MV_PLATFORM_LINUX
void run_platform_report_x11_tests(tests::TTestContext& tests);
#endif

void run_platform_report_tests(tests::TTestContext& tests)
{
    for (const auto boundary : { EWorkerBoundary::declaration_failure, EWorkerBoundary::declaration_busy,
        EWorkerBoundary::closed_retry, EWorkerBoundary::closed_busy, EWorkerBoundary::closed_accepted_busy,
        EWorkerBoundary::closed_delivery_failure, EWorkerBoundary::stop_before_accepted,
        EWorkerBoundary::registration_failure, EWorkerBoundary::before_activation, EWorkerBoundary::during_authoring,
        EWorkerBoundary::schema_cancel, EWorkerBoundary::validation, EWorkerBoundary::publication, EWorkerBoundary::consumer_cancel,
        EWorkerBoundary::closed_failure, EWorkerBoundary::rejected_status, EWorkerBoundary::rejected_withdrawal,
        EWorkerBoundary::closed_refresh, EWorkerBoundary::closing_registration })
    {
        worker_boundary(tests, boundary);
    }
    status_bytes(tests);
    shared_mode_values(tests);
    malformed(tests);
    fact_provenance(tests);
    randr_contract(tests);
#if MV_PLATFORM_WINDOWS
    run_platform_report_windows_tests(tests);
#elif MV_PLATFORM_LINUX
    worker_boundary(tests, EWorkerBoundary::pending_reply);
    worker_boundary(tests, EWorkerBoundary::stop_parked);
    run_platform_report_x11_tests(tests);
#endif
}

int run_platform_report_focused()
{
    tests::TTestContext tests;
    run_platform_report_tests(tests);
    return tests.report("PlatformReport");
}
