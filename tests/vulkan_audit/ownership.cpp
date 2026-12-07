
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    ownership.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    06 Dec 26
//
//  Production capture with delayed Host responses and poisoned released backing.

#include "framework/system/system_ids.hpp"
#include "tests/environment/local_type_ids.hpp"
#include "tests/vulkan_audit/controlled.hpp"
#include "rendering/runtime/render_worker.hpp"
#include "tests/support/report_fixture.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include "framework/services/service_borrow.hpp"
#include "data_model/document_translation.hpp"
#include "data_model/document_copy.hpp"
#include <vector>
#include <climits>
#include <limits>

namespace audit_tests
{
using namespace rendering::vulkan;
using namespace platform_report_v1;
SAccess controlled_access() noexcept;

static bool source_report(CBakedDocumentBlock& result, const std::uint64_t capture) noexcept
{
    platform::runtime::SReportCandidate candidate;
    PlatformReportHeader& h = candidate.header;
    h.kind = PlatformReportKind::platform_report;
    h.schema_version = 1u;
    h.platform = PlatformBackend::windows;
    h.query_profile = PlatformQueryProfile::windows_desktop_discovery_v1;
    h.clock = PlatformClock::system_awake_ns;
    h.visibility_scope = PlatformVisibilityScope::calling_session;
    h.platform_instance = 7u;
    h.capture_id = capture;
    h.capture_begin_ns = 10u;
    h.capture_end_ns = 20u;
    h.capture_attempts = h.native_calls = 1u;
    h.native_limits = platform::reports::k_native_limits;
    h.schema_limits = platform::reports::schema_limits({});
    h.discovery = PlatformDiscovery::unsupported;
    h.coverage = PlatformCoverage::limited;
    h.inventory_query_id = 1u;
    h.consistency_query_id = 2u;
    h.adapters = h.sources = h.displays = h.paths = h.mode_catalogues = { -1, 0, 0u };
    h.queries = { 1, 0, 2u };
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
    return candidate.queries.push_back(q) && tests::compose_report(candidate, result);
}

struct SAuditPrepDomain : rendering::SRenderingWork
{
    using SRenderingWork::SRenderingWork;
    static constexpr thread_ids::id_type k_thread = thread_ids::render_prep;
};

struct SProbe
{
    tests::TTestContext& test;
    std::vector<threading::CErasedPodMsg> pods, replies;
    threading::CErasedOwnerMsg owner;
    modules::CCommunication communication{ functions, this };
    rendering::SWorkerConfiguration configuration{ { 8u }, thread_ids::render_prep };
    modules::SExecutionContext context{ setup() };
    rendering::TRenderWorker<SAuditPrepDomain, CPrepPeer> worker{ context };
    CPrepPeer& prep{ worker.peer_work() };
    rendering::CPlatformDependency dependency;
    SAccess access{ controlled_access() };
    CBakedDocumentBlock source, output;
    services::SFacilitySnapshotV1 snapshot;
    SSchemaOutputV1 descriptor;
    modules::SImplementationIdentity implementation;
    bool stopped{}, absent{}, corrupt{}, lose_provider{}, busy{}, released_source{}, released_output{}, disposed{};
    bool admission_closed{}, pressure{};
    unsigned admission_index{}, close_at{ UINT_MAX }, after_closed{}, submission_calls{}, release_busy{}, disposal_busy{};
    unsigned returns{}, new_after_stop{}, schema_requests{};
    unsigned provider_status_case{};
    bool corrupt_bytes{};
    bool hold_refresh{}, master_pending{}, cancelled_refresh{}, stale_close{}, check_close_negatives{}, close_settled{};
    unsigned semantic_close_busy{}, close_requests{}, cancelled_terminals{}, bad_source{};
    std::uint64_t last_close_request{};
    services::ServiceRequest held_refresh;
    std::int32_t held_refresh_slot{ -1 };
    std::uint64_t source_capture{ 9u }, revision{ 41u };

    explicit SProbe(tests::TTestContext& tests) : test{ tests }
    {
        prep.activate({ { 71u }, { 10u }, { 9u } });
        implementation.role = mount_point_ids::platform;
    }
    modules::SExecutionContext setup() noexcept
    {
        modules::SExecutionContext value;
        value.instance = { 8u };
        value.endpoint = { 10u };
        value.communication = &communication;
        value.creation_context = &configuration;
        value.address = system_ids::ops::make_system_id(module_ids::rendering, thread_ids::render_prep);
        return value;
    }
    static modules::ESubmission MV_STD_ABI_CALL post(void* const cookie, const modules::SDestination&,
        const threading::CErasedPodMsg& pod) noexcept
    {
        SProbe& self = *static_cast<SProbe*>(cookie);
        const bool fresh = pod.is_payload_a<services::OpenServiceRequest>() || pod.is_payload_a<services::FacilityReadRequest>() ||
            pod.is_payload_a<services::ServiceRequest>();
        if (self.stopped && fresh) ++self.new_after_stop;
        if (fresh && self.admission_closed) ++self.after_closed;
        if (fresh && (self.admission_index++ == self.close_at))
        {
            self.admission_closed = true;
            return modules::ESubmission::closed;
        }
        if (self.pressure && ((++self.submission_calls & 1u) != 0u))
        {
            return modules::ESubmission::busy;
        }
        if (self.busy) return modules::ESubmission::busy;
        self.pods.push_back(pod);
        return modules::ESubmission::accepted;
    }
    static modules::ESubmission MV_STD_ABI_CALL post_owner(void* const cookie, const modules::SDestination&,
        threading::CErasedOwnerMsg&& message) noexcept
    {
        SProbe& self = *static_cast<SProbe*>(cookie);
        if (self.stopped) ++self.new_after_stop;
        if (self.admission_closed) ++self.after_closed;
        if (self.admission_index++ == self.close_at)
        {
            self.admission_closed = true;
            return modules::ESubmission::closed;
        }
        if (self.pressure && ((++self.submission_calls & 1u) != 0u))
        {
            return modules::ESubmission::busy;
        }
        if (self.busy) return modules::ESubmission::busy;
        TEST_EXPECT(self.test, !self.owner.has_owner());
        self.owner = std::move(message);
        return modules::ESubmission::accepted;
    }
    static inline const modules::SCommunicationV1 functions{ &post, &post_owner };
    template<typename T> void reply(const std::int32_t slot, const T& value)
    {
        replies.push_back(threading::make_pod_message(slot, value));
    }
    services::SFacilityGrant grant()
    {
        source = {};
        TEST_EXPECT(test, source_report(source, source_capture));
        schema::CBakedDataBlock checked;
        schema::SDataBlockDiagnostic diagnostic;
        TEST_EXPECT(test, checked.attach_asset(CAssetId{ 301u }, source.buffer_bytes().const_view(), diagnostic));
        TEST_EXPECT(test, (platform::reports::validate_report(checked, { { 7u }, source_capture }, {}).reason == platform::reports::EReason::none));
        snapshot = {};
        snapshot.kind = schema::ESchemaOutput::runtime_data_block;
        snapshot.provider = { corrupt ? 99u : 7u };
        snapshot.revision = revision;
        snapshot.status = platform::reports::encode_status({ source_capture, {}, platform::reports::ELastUpdate::succeeded });
        if (provider_status_case == 1u)
        {
            snapshot.status = platform::reports::encode_status({ (source_capture + 1u),
                { platform::reports::EStage::capture, platform::reports::EReason::native_failure }, platform::reports::ELastUpdate::failed });
        }
        if (provider_status_case == 2u)
        {
            snapshot.status = platform::reports::encode_status({ source_capture, {}, platform::reports::ELastUpdate::succeeded, true });
        }
        if (provider_status_case == 3u)
        {
            snapshot.status = platform::reports::encode_status({ (source_capture - 1u), {}, platform::reports::ELastUpdate::succeeded });
        }
        if (corrupt_bytes) source.buffer_bytes().data()[0] ^= 0xffu;
        snapshot.bytes = source.buffer_bytes().const_view();
        released_source = false;
        return { CAssetAcquisitionId{ 101u }, &snapshot };
    }
    void prepare()
    {
        stopped = true;
        dependency.close();
        prep.close();
    }
    void consume_pod(const threading::CErasedPodMsg& pod)
    {
        const std::int32_t slot = pod.query_async_slot();
        SMessage peer;
        services::OpenServiceRequest open;
        services::FacilityReadRequest read;
        services::ServiceRequest refresh;
        services::CloseServiceRequest close;
        services::CancelServiceRequest cancel;
        AssetReleaseRequest release;
        AssetDisposeRequest dispose;
        if (pod.copy_payload_to(peer))
        {
            if (peer.kind == EMessage::control)
            {
                peer.kind = EMessage::result;
                peer.outcome = EOutcome::success;
                peer.generation = 1u;
                reply(slot, peer);
            }
            else if (peer.kind == EMessage::access)
            {
                peer.kind = EMessage::grant;
                peer.outcome = EOutcome::success;
                peer.grant = 19u;
                peer.view = &access;
                reply(slot, peer);
            }
            else if (peer.kind == EMessage::returned) ++returns;
            else TEST_EXPECT(test, (peer.kind == EMessage::cancel));
        }
        else if (pod.copy_payload_to(open))
        {
            reply(slot, services::OpenServiceResult{ open.request, { 51u }, { 7u }, services::EServiceStatus::success });
        }
        else if (pod.copy_payload_to(read))
        {
            services::FacilityReadResult result{ grant() };
            result.request = read.request;
            result.status = services::EServiceStatus::success;
            result.available = 1u;
            reply(slot, result);
        }
        else if (pod.copy_payload_to(refresh))
        {
            TEST_EXPECT(test, (refresh.flags == services::k_snapshot_on_success));
            ++source_capture;
            revision += 3u;
            services::ServiceReply result;
            result.route = refresh.route;
            result.request = refresh.request;
            result.opcode = refresh.opcode;
            result.status = services::EServiceStatus::success;
            result.notice = services::EServiceNotice::acknowledged;
            reply(slot, result);
            if (hold_refresh)
            {
                held_refresh = refresh;
                held_refresh_slot = slot;
                master_pending = true;
                return;
            }
            result.notice = services::EServiceNotice::completed;
            const services::SFacilityGrant exact = grant();
            result.payload_size = sizeof(exact);
            std::memcpy(result.payload, &exact, sizeof(exact));
            reply(slot, result);
        }
        else if (pod.copy_payload_to(close))
        {
            ++close_requests;
            TEST_EXPECT(test, (close.route.value == 51u) && (close.request.value > last_close_request));
            last_close_request = close.request.value;
            services::ServiceReply result;
            result.route = close.route;
            result.request = close.request;
            result.status = master_pending ? services::EServiceStatus::busy :
                (stale_close ? services::EServiceStatus::stale : services::EServiceStatus::success);
            if (check_close_negatives)
            {
                check_close_negatives = false;
                for (unsigned malformed = 0u; malformed < 6u; ++malformed)
                {
                    services::ServiceReply wrong = result;
                    std::int32_t wrong_slot = slot;
                    if (malformed == 0u) ++wrong.route.value;
                    else if (malformed == 1u) ++wrong.request.value;
                    else if (malformed == 2u) wrong.notice = services::EServiceNotice::acknowledged;
                    else if (malformed == 3u) wrong.opcode = platform::reports::k_refresh;
                    else if (malformed == 4u) ++wrong_slot;
                    else wrong.status = services::EServiceStatus::invalid_request;
                    TEST_EXPECT(test, !prep.audit().host(threading::make_pod_message(wrong_slot, wrong)));
                    SAuditResult premature;
                    TEST_EXPECT(test, prep.audit().pending() && !prep.audit().take_result(premature));
                }
            }
            if (bad_source)
            {
                const threading::CErasedPodMsg valid = threading::make_pod_message(slot, result);
                modules::SInvocation invocation;
                invocation.event = modules::EExecutionEvent::message;
                invocation.message = &valid;
                invocation.source.kind = connections::SSource::EKind::host;
                invocation.source.address = system_ids::host;
                if (bad_source == 1u) invocation.source.address = context.address;
                else if (bad_source == 2u) invocation.source.endpoint = { 10u };
                else if (bad_source == 3u) invocation.source.connection = { 71u };
                else invocation.source.kind = connections::SSource::EKind::direct;
                modules::SExecutionProgress progress;
                TEST_EXPECT(test, (worker.dispatch(invocation, progress) == modules::EExecutionStatus::failed));
                bad_source = 0u;
                // The forged source must not consume the otherwise valid close.
                TEST_EXPECT(test, prep.audit().host(valid));
                close_settled = true;
                return;
            }
            if (master_pending)
            {
                TEST_EXPECT(test, cancelled_refresh && stopped && (semantic_close_busy < 3u));
                ++semantic_close_busy;
                SAuditResult premature;
                TEST_EXPECT(test, prep.audit().pending() && prep.pending() && !prep.audit().take_result(premature));
            }
            else close_settled = true;
            reply(slot, result);
        }
        else if (pod.copy_payload_to(cancel) && hold_refresh)
        {
            TEST_EXPECT(test, master_pending && !cancelled_refresh &&
                (cancel.route.value == held_refresh.route.value) && (cancel.request.value == held_refresh.request.value));
            cancelled_refresh = true;
            ++cancelled_terminals;
            services::ServiceReply result;
            result.route = cancel.route;
            result.request = cancel.request;
            result.opcode = held_refresh.opcode;
            result.status = services::EServiceStatus::cancelled;
            reply(held_refresh_slot, result);
        }
        else if (pod.copy_payload_to(release))
        {
            if (release_busy)
            {
                --release_busy;
                reply(slot, AssetReleaseResult{ release.acquisition, EAssetStatus::busy });
                return;
            }
            if (release.acquisition == CAssetAcquisitionId{ 101u })
            {
                TEST_EXPECT(test, !released_source);
                released_source = true;
                source = {};
                snapshot = {};
            }
            else
            {
                TEST_EXPECT(test, (release.acquisition == CAssetAcquisitionId{ 102u }) && !released_output);
                released_output = true;
                output = {};
                descriptor = {};
            }
            reply(slot, AssetReleaseResult{ release.acquisition, EAssetStatus::success });
        }
        else if (pod.copy_payload_to(dispose))
        {
            TEST_EXPECT(test, released_output && (dispose.asset == CAssetId{ 201u }));
            if (disposal_busy)
            {
                --disposal_busy;
                reply(slot, AssetDisposeResult{ dispose.asset, EAssetStatus::busy });
                return;
            }
            disposed = true;
            reply(slot, AssetDisposeResult{ dispose.asset, EAssetStatus::success });
        }
        else TEST_EXPECT(test, pod.is_payload_a<SchemaProcessCancel>() || pod.is_payload_a<services::CancelServiceRequest>());
    }
    void consume_owner()
    {
        const std::int32_t slot = owner.query_async_slot();
        if (owner.is_message_a<modules::AcquireModuleDependencyRequest>())
        {
            modules::ModuleResult result;
            result.action = modules::EModuleAction::acquire;
            result.notice = modules::EModuleNotice::completed;
            result.status = absent ? modules::EModuleStatus::not_loaded : modules::EModuleStatus::success;
            result.instance = { 7u };
            result.module = module_ids::platform;
            result.available = 1u;
            result.dependency = 61u;
            result.identity = &implementation;
            reply(slot, result);
        }
        else
        {
            const auto* const request = owner.owner().payload<SchemaProcessRequest>();
            TEST_EXPECT(test, request != nullptr);
            if (!request) return;
            ++schema_requests;
            TEST_EXPECT(test, !source.is_ready());
            const schema::SSchemaAssemblyPlan plan{ request->operation, request->output_kind, request->input_count };
            const schema::SSchemaProcessSource inputs[3]{ { &request->inputs.slots[0].document }, { &request->inputs.slots[1].document } };
            schema::SSchemaProcessingDiagnostic error;
            TEST_EXPECT(test, schema::process_schema(plan, inputs, {}, output, error));
            descriptor.kind = schema::ESchemaOutput::runtime_data_block;
            descriptor.bytes = output.buffer_bytes().const_view();
            released_output = disposed = false;
            reply(slot, SchemaProcessAccepted{ request->request_id });
            reply(slot, SchemaProcessResult{ request->request_id, request->output_kind,
                { CAssetId{ 201u }, CAssetAcquisitionId{ 102u }, &descriptor } });
        }
        owner = {};
    }
    void turn()
    {
        if (!replies.empty())
        {
            const threading::CErasedPodMsg message = replies.front();
            replies.erase(replies.begin());
            bool handled{};
            if (message.is_payload_a<SMessage>()) TEST_EXPECT(test, prep.receive(message, false));
            else if (message.is_payload_a<modules::ModuleResult>()) TEST_EXPECT(test, dependency.consume(message));
            else TEST_EXPECT(test, prep.host(message, handled) && handled);
        }
        else if (!pods.empty())
        {
            const threading::CErasedPodMsg pod = pods.front();
            pods.erase(pods.begin());
            consume_pod(pod);
        }
        else if (owner.has_owner()) consume_owner();
        if (lose_provider && source.is_ready())
        {
            modules::SExecutionNotification notice;
            notice.dependency = 61u;
            notice.provider = { 7u };
            dependency.unavailable(notice);
            lose_provider = false;
        }
        bool continuation{};
        TEST_EXPECT(test, prep.audit().progress(prep, &dependency, continuation));
        TEST_EXPECT(test, prep.service(communication, { 71u }, false, dependency));
        TEST_EXPECT(test, dependency.progress(communication));
    }
    bool finish(SAuditResult& result, const unsigned prepare_at = UINT_MAX)
    {
        for (unsigned step = 0u; step < 400u; ++step)
        {
            if (step == prepare_at) prepare();
            turn();
            if (prep.audit().take_result(result))
            {
                return true;
            }
        }
        return false;
    }
};

void ownership_cases(tests::TTestContext& test, const unsigned group)
{
    const bool ordinary = (group == 0u) || (group == 25u);
    const unsigned first_scenario = (group == 25u) ? 5u : 0u;
    for (unsigned scenario = first_scenario; ordinary && (scenario < (first_scenario + 5u)); ++scenario)
    {
        SProbe probe{ test };
        probe.absent = scenario == 2u;
        probe.corrupt = scenario == 3u;
        probe.lose_provider = scenario == 4u;
        if ((scenario == 5u) || (scenario == 7u)) probe.provider_status_case = 1u;
        if (scenario == 6u) probe.provider_status_case = 2u;
        if (scenario == 8u) probe.provider_status_case = 3u;
        probe.corrupt_bytes = scenario == 9u;
        const EDisplayMode mode = ((scenario == 1u) || (scenario == 7u)) ? EDisplayMode::refresh : EDisplayMode::current;
        TEST_EXPECT(test, (probe.prep.audit().capture({ 1u, {}, mode }) == EAuditOutcome::success));
        TEST_EXPECT(test, (probe.prep.audit().capture({ 2u }) == EAuditOutcome::busy));
        TEST_EXPECT(test, (probe.prep.audit().cancel(2u) == EAuditOutcome::not_pending));
        SAuditResult result;
        TEST_EXPECT(test, probe.finish(result));
        TEST_EXPECT(test, (result.outcome == EAuditOutcome::success) && result.published && result.cleanup_complete);
        const bool platform = (scenario < 2u) || ((scenario >= 4u) && (scenario <= 6u));
        TEST_EXPECT(test, ((result.provenance.platform_status == EQueryStatus::success) == platform));
        if (platform)
        {
            TEST_EXPECT(test, (result.provenance.platform.capture_id == probe.source_capture) && (result.provenance.revision == probe.revision));
            if (scenario == 5u) TEST_EXPECT(test, (result.provenance.provider_status.completed_capture == (probe.source_capture + 1u)));
            if (scenario == 6u) TEST_EXPECT(test, result.provenance.provider_status.in_progress);
        }
        TEST_EXPECT(test, probe.released_output && probe.disposed && !probe.source.is_ready() && !probe.output.is_ready());
        TEST_EXPECT(test, probe.prep.audit().live({ result.generation, 1u }));
        CDocumentWriteResult json;
        TEST_EXPECT(test, probe.prep.audit().inspect_current(json));
        probe.prep.return_access();
        TEST_EXPECT(test, !probe.prep.audit().live({ result.generation, 1u }));
        TEST_EXPECT(test, probe.prep.audit().inspect_current(json));
    }
    if (ordinary) return;
    const unsigned first = (group - 1u) << 2u;
    const unsigned end = std::min(95u, (first + 4u));
    for (unsigned boundary = first; boundary < end; ++boundary)
    {
        SProbe probe{ test };
        TEST_EXPECT(test, (probe.prep.audit().capture({ 1u, {}, EDisplayMode::refresh }) == EAuditOutcome::success));
        SAuditResult result;
        TEST_EXPECT(test, probe.finish(result, boundary));
        TEST_EXPECT(test, result.cleanup_complete && !probe.new_after_stop);
        if (probe.stopped) TEST_EXPECT(test, (result.outcome == EAuditOutcome::cancelled) && !result.published);
        if (probe.schema_requests) TEST_EXPECT(test, probe.released_output && probe.disposed);
    }
}

void admission_cases(tests::TTestContext& test)
{
    for (unsigned boundary = 0u; boundary < 4u; ++boundary)
    {
        SProbe probe{ test };
        probe.close_at = boundary;
        TEST_EXPECT(test, (probe.prep.audit().capture({ 1u, {}, EDisplayMode::refresh }) == EAuditOutcome::success));
        SAuditResult result;
        TEST_EXPECT(test, probe.finish(result));
        TEST_EXPECT(test, probe.admission_closed && !probe.after_closed && result.cleanup_complete &&
            (result.outcome == EAuditOutcome::cancelled) && !result.published);
        TEST_EXPECT(test, (probe.prep.audit().capture({ 2u }) == EAuditOutcome::cancelled));
    }
    SProbe probe{ test };
    probe.pressure = true;
    probe.release_busy = probe.disposal_busy = 3u;
    TEST_EXPECT(test, (probe.prep.audit().capture({ 1u }) == EAuditOutcome::success));
    SAuditResult first;
    TEST_EXPECT(test, probe.finish(first) && first.published && first.cleanup_complete && !probe.release_busy && !probe.disposal_busy);
    const SLiveDeviceReference previous{ first.generation, 1u };
    TEST_EXPECT(test, probe.prep.audit().live(previous));
    SAuditRequest limited{ 2u, {}, EDisplayMode::none };
    limited.limits.calls = 1u;
    TEST_EXPECT(test, (probe.prep.audit().capture(limited) == EAuditOutcome::success));
    SAuditResult failed;
    TEST_EXPECT(test, probe.finish(failed) && (failed.outcome == EAuditOutcome::failed) && failed.retained_current && failed.cleanup_complete);
    TEST_EXPECT(test, (failed.native_failure.status == EQueryStatus::limited) && (failed.native_failure.limit == EAuditLimit::calls) &&
        (failed.native_failure.requested > failed.native_failure.allowed));
    TEST_EXPECT(test, probe.prep.audit().live(previous));
    CBakedDocumentBlock retained;
    SAuditProvenance provenance;
    TEST_EXPECT(test, probe.prep.audit().read_current(retained, provenance) && (provenance.capture == first.generation));
    TEST_EXPECT(test, (probe.prep.audit().capture({ 1u }) == EAuditOutcome::failed));
    TEST_EXPECT(test, (probe.prep.audit().capture({ 3u }) == EAuditOutcome::success));
    TEST_EXPECT(test, (probe.prep.audit().cancel(1u) == EAuditOutcome::not_pending));
    SAuditResult next;
    TEST_EXPECT(test, probe.finish(next) && next.published && (next.generation > first.generation));
    TEST_EXPECT(test, !probe.prep.audit().live(previous) && probe.prep.audit().live({ next.generation, 1u }));
    schema::CBakedDataBlock old;
    schema::SDataBlockDiagnostic storage;
    schema::CDataBlockView view;
    schema::SDataOperationDiagnostic diagnostic;
    TEST_EXPECT(test, old.adopt_local(std::move(retained), storage) && view.bind(old, {}, diagnostic) &&
        validate_audit(view, provenance) && inspect_audit(view).report.succeeded());
}

void close_cases(tests::TTestContext& test)
{
    // The provider's master remains live after the cancelled consumer terminal.
    // Keep it held through three terminal busy closes and additional serviced
    // turns; transport backpressure is injected independently.
    SProbe probe{ test };
    TEST_EXPECT(test, (probe.prep.audit().capture({ 1u }) == EAuditOutcome::success));
    SAuditResult initial;
    TEST_EXPECT(test, probe.finish(initial) && initial.published && initial.cleanup_complete);
    CDocumentWriteResult before;
    TEST_EXPECT(test, probe.prep.audit().inspect_current(before));
    probe.hold_refresh = probe.pressure = probe.check_close_negatives = true;
    probe.close_settled = false;
    const unsigned prior_closes = probe.close_requests;
    TEST_EXPECT(test, (probe.prep.audit().capture({ 2u, {}, EDisplayMode::refresh }) == EAuditOutcome::success));
    unsigned held_turns{};
    for (unsigned step = 0u; (step < 400u) && (probe.semantic_close_busy < 3u); ++step)
    {
        probe.turn();
        if (probe.master_pending && !probe.stopped)
        {
            probe.admission_closed = true;
            probe.prepare();
        }
        SAuditResult premature;
        TEST_EXPECT(test, !probe.prep.audit().take_result(premature));
    }
    TEST_EXPECT(test, (probe.semantic_close_busy == 3u) && probe.master_pending && !probe.close_settled);
    // Consume the last busy reply, then hold transport capacity while the actual
    // master completion is still deliberately withheld.
    probe.busy = true;
    for (; held_turns < 4u; ++held_turns)
    {
        probe.turn();
        SAuditResult premature;
        TEST_EXPECT(test, probe.prep.audit().pending() && probe.prep.pending() && !probe.prep.audit().take_result(premature));
    }
    probe.master_pending = false;
    probe.busy = false;
    SAuditResult cancelled;
    TEST_EXPECT(test, probe.finish(cancelled) && (cancelled.outcome == EAuditOutcome::cancelled) &&
        cancelled.cleanup_complete && !cancelled.published && cancelled.retained_current && (cancelled.correlation == 2u));
    TEST_EXPECT(test, probe.close_settled && (probe.close_requests == (prior_closes + 4u)) &&
        (probe.cancelled_terminals == 1u) && !probe.after_closed && !probe.new_after_stop);
    SAuditResult duplicate;
    TEST_EXPECT(test, !probe.prep.audit().take_result(duplicate));
    TEST_EXPECT(test, (probe.prep.audit().capture({ 3u }) == EAuditOutcome::cancelled));
    CDocumentWriteResult after;
    TEST_EXPECT(test, probe.prep.audit().inspect_current(after) && before.report.succeeded() &&
        (before.output.size() == after.output.size()) && !std::memcmp(before.output.data(), after.output.data(), before.output.size()));

    // Provider retirement can remove an idle route while an independently
    // acquired snapshot is still protected. Its close terminal is then stale.
    SProbe lost{ test };
    lost.lose_provider = lost.stale_close = lost.pressure = lost.check_close_negatives = true;
    lost.release_busy = 2u;
    TEST_EXPECT(test, (lost.prep.audit().capture({ 1u }) == EAuditOutcome::success));
    SAuditResult retained;
    TEST_EXPECT(test, lost.finish(retained) && retained.published && retained.cleanup_complete &&
        (retained.provenance.platform_status == EQueryStatus::success));
    TEST_EXPECT(test, lost.released_source && lost.close_settled && !lost.release_busy &&
        (lost.close_requests == 1u) && lost.released_output && lost.disposed);
    TEST_EXPECT(test, lost.prep.audit().inspect_current(after));

    // Exercise the production worker's Host-source gate with an otherwise exact
    // close reply. Each rejection leaves that reply available to settle cleanup.
    for (unsigned source = 1u; source <= 4u; ++source)
    {
        SProbe forged{ test };
        forged.bad_source = source;
        TEST_EXPECT(test, (forged.prep.audit().capture({ 1u }) == EAuditOutcome::success));
        SAuditResult result;
        TEST_EXPECT(test, forged.finish(result) && result.cleanup_complete &&
            (result.outcome == EAuditOutcome::cancelled) && forged.close_settled);
    }
}


static bool platform_section(const schema::CDataBlockView& view, const SAuditProvenance& provenance)
{
    CLiveDocument source;
    schema::CResolvedTypes types;
    schema::SDiagnostic error;
    if (!document_parser::parse(platform::reports::schema_source(), source).accepted() || !types.resolve(source, error))
    {
        return false;
    }
    platform::reports::CReportValidation check;
    platform::reports::SFailure failure = check.begin_section(view,
        view.find_instance(CStringView{ "PlatformReportHeader" }, CStringView{ "report" }), provenance.platform, types);
    bool complete{};
    while (!complete && (failure.reason == platform::reports::EReason::none)) failure = check.advance(complete);
    return complete && (failure.reason == platform::reports::EReason::none);
}

static CDocumentWriteResult mode_roundtrip(CLiveDocument& authored)
{
    const schema::SSchemaAssemblyPlan plan{ schema::ESchemaAssembly::existing, schema::ESchemaOutput::runtime_data_block, 1u };
    const schema::SSchemaProcessSource inputs[3]{ { &authored } };
    schema::SSchemaProcessingDiagnostic process;
    CBakedDocumentBlock bytes;
    schema::CBakedDataBlock block, independent;
    schema::SDataBlockDiagnostic storage;
    schema::SDataOperationDiagnostic diagnostic;
    schema::CDataBlockView view;
    if (!schema::process_schema(plan, inputs, {}, bytes, process) || !block.adopt_local(std::move(bytes), storage) ||
        !view.bind(block, {}, diagnostic) || !schema::repack_data(view, {}, independent, diagnostic))
    {
        return {};
    }
    view.clear();
    block.clear();
    authored = {};
    if (!view.bind(independent, {}, diagnostic)) return {};
    return inspect_audit(view);
}

void mode_cases(tests::TTestContext& test)
{
    static constexpr char values[] = R"json({"data":{"PlatformDisplayModeValue":{"mode_values":{"data":[{
      "known_fields":{"extent":true,"refresh":true,"depth":true,"scan":true,"scaling":true,"rotation":true},
      "extent":{"width":1920,"height":1080},"refresh":{"precision":"rational","numerator":60000,"denominator":1001},
      "bits_per_pixel":32,"scan":{"value":"progressive","native_code":1},
      "scaling":{"value":"unknown","native_code":0},"rotation":{"value":"identity","native_code":1}
    }]}}}})json";
    CLiveDocument declarations;
    schema::CResolvedTypes canonical;
    schema::SDiagnostic error;
    TEST_EXPECT(test, document_parser::parse(platform::reports::schema_source(), declarations).accepted() && canonical.resolve(declarations, error));
    for (unsigned scenario = 0u; scenario < 8u; ++scenario)
    {
        CLiveDocument document, rows_source;
        TEST_EXPECT(test, document_parser::parse(platform::reports::schema_source(), document).accepted());
        TEST_EXPECT(test, document_parser::parse({ reinterpret_cast<const std::uint8_t*>(values), (sizeof(values) - 1u), 1u }, rows_source).accepted());
        const CNodeKey copied = document_translation::copy_subtree(document, rows_source,
            rows_source.object_child(rows_source.root(), CStringView{ "data" }), CStringView{ "data" });
        TEST_EXPECT(test, copied && document.append_child(document.root(), copied).succeeded());
        const CNodeKey group = document.object_child(copied, CStringView{ "PlatformDisplayModeValue" });
        const CNodeKey collection = document.first_child(group);
        const CNodeKey row = document.first_child(document.first_child(collection));
        const CNodeKey extent = document.object_child(row, CStringView{ "extent" });
        if (scenario == 1u)
        {
            // Both outer and nested named order differ from canonical declaration order.
            const CNodeKey first = document.first_child(row);
            const CNodeKey nested = document.first_child(extent);
            TEST_EXPECT(test, document.detach(first) && document.append_child(row, first).succeeded());
            TEST_EXPECT(test, document.detach(nested) && document.append_child(extent, nested).succeeded());
        }
        else if (scenario == 2u) TEST_EXPECT(test, document.erase(document.first_child(extent)));
        else if (scenario == 3u) TEST_EXPECT(test, document.append_child(extent, document.create_unsigned_integer(1u, CStringView{ "extra" })).succeeded());
        else if (scenario == 4u)
        {
            const CNodeKey width = document.first_child(extent);
            TEST_EXPECT(test, document.erase_payload(width) && document.attach_payload(width, document.create_string(CStringView{ "wrong" })).is_valid());
        }
        else if (scenario == 5u) TEST_EXPECT(test, document.set_name(extent, CStringView{ "redirected" }));
        else if (scenario == 6u) TEST_EXPECT(test, document.set_name(collection, CStringView{ "redirected" }));
        else if (scenario == 7u) TEST_EXPECT(test, document.erase_payload(extent) && document.attach_payload(extent, document.create_null()).is_valid());
        CBakedDocumentBlock saved;
        CLiveDocument baseline;
        TEST_EXPECT(test, document_translation::bake(document, saved) && document_translation::promote(saved.document(), baseline));
        const bool prepared = prepare_platform_modes(document, canonical);
        TEST_EXPECT(test, (prepared == (scenario < 2u)));
        if (!prepared)
        {
            // Correspondence failure occurs before mutation of even the first row.
            CBakedDocumentBlock unchanged;
            TEST_EXPECT(test, document_translation::bake(document, unchanged));
            const CDocumentWriteResult before = document_writer::write(saved.document());
            const CDocumentWriteResult after = document_writer::write(unchanged.document());
            TEST_EXPECT(test, before.report.succeeded() && after.report.succeeded() &&
                (before.output.size() == after.output.size()) && !std::memcmp(before.output.data(), after.output.data(), before.output.size()));
            continue;
        }
        const CDocumentWriteResult before = mode_roundtrip(baseline);
        const CDocumentWriteResult after = mode_roundtrip(document);
        TEST_EXPECT(test, before.report.succeeded() && after.report.succeeded() &&
            (before.output.size() == after.output.size()) && !std::memcmp(before.output.data(), after.output.data(), before.output.size()));
    }
}

void section_cases(tests::TTestContext& test)
{
    SProbe probe{ test };
    TEST_EXPECT(test, (probe.prep.audit().capture({ 1u }) == EAuditOutcome::success));
    SAuditResult result;
    TEST_EXPECT(test, probe.finish(result) && result.published);
    schema::CBakedDataBlock block, independent;
    schema::SDataBlockDiagnostic storage;
    schema::SDataOperationDiagnostic diagnostic;
    schema::CDataBlockView view;
    TEST_EXPECT(test, block.adopt_local(std::move(result.report), storage) && view.bind(block, {}, diagnostic));
    TEST_EXPECT(test, platform_section(view, result.provenance));
    TEST_EXPECT(test, (platform::reports::validate_report(block, result.provenance.platform, {}).reason == platform::reports::EReason::invalid_data));
    schema::CDataValueView row, member;
    CByteConstView bytes;
    TEST_EXPECT(test, view.value(view.find_instance(CStringView{ "RenderingAuditHeader" }, CStringView{ "rendering_audit" }), 0u, row) &&
        view.member(row, CStringView{ "owner" }, member) && view.bytes(member, bytes));
    std::uint64_t saved{};
    std::memcpy(&saved, bytes.data(), sizeof(saved));
    const std::uint64_t wrong = saved + 1u;
    std::memcpy(const_cast<std::uint8_t*>(bytes.data()), &wrong, sizeof(wrong));
    TEST_EXPECT(test, platform_section(view, result.provenance) && !validate_audit(view, result.provenance));
    std::memcpy(const_cast<std::uint8_t*>(bytes.data()), &saved, sizeof(saved));
    TEST_EXPECT(test, view.value(view.find_collection(CStringView{ "VulkanAuditPhysicalDeviceProperties" }, CStringView{ "vulkan_properties" }), 0u, row));
    schema::CDataValueView limits;
    TEST_EXPECT(test, view.member(row, CStringView{ "limits" }, limits) && view.member(limits, CStringView{ "timestampPeriod" }, member) && view.bytes(member, bytes));
    float finite{};
    std::memcpy(&finite, bytes.data(), sizeof(finite));
    const float invalid_float = std::numeric_limits<float>::quiet_NaN();
    std::memcpy(const_cast<std::uint8_t*>(bytes.data()), &invalid_float, sizeof(invalid_float));
    TEST_EXPECT(test, platform_section(view, result.provenance) && !validate_audit(view, result.provenance));
    std::memcpy(const_cast<std::uint8_t*>(bytes.data()), &finite, sizeof(finite));
    schema::SDataTextView native_name;
    TEST_EXPECT(test, view.member(row, CStringView{ "deviceName" }, member) && view.text(member, native_name));
    char* const name_bytes = const_cast<char*>(native_name.stored_text.cstring());
    const char first = name_bytes[0];
    name_bytes[0] = static_cast<char>(0xff);
    TEST_EXPECT(test, platform_section(view, result.provenance) && !validate_audit(view, result.provenance));
    name_bytes[0] = first;
    TEST_EXPECT(test, view.value(view.find_collection(CStringView{ "PlatformQueryResult" }, CStringView{ "queries" }), 0u, row) &&
        view.member(row, CStringView{ "native_error" }, member) && view.bytes(member, bytes));
    std::uint32_t native{};
    std::memcpy(&native, bytes.data(), sizeof(native));
    const std::uint32_t corrupt = 87u;
    std::memcpy(const_cast<std::uint8_t*>(bytes.data()), &corrupt, sizeof(corrupt));
    TEST_EXPECT(test, !platform_section(view, result.provenance) && !validate_audit(view, result.provenance));
    std::memcpy(const_cast<std::uint8_t*>(bytes.data()), &native, sizeof(native));
    CBakedDocumentBlock exported;
    TEST_EXPECT(test, schema::export_data(view, {}, exported, diagnostic));
    CLiveDocument authored;
    TEST_EXPECT(test, document_translation::promote(exported.document(), authored));
    const CNodeKey data = authored.object_child(authored.root(), CStringView{ "data" });
    const CNodeKey queries = authored.object_child(data, CStringView{ "PlatformQueryResult" });
    const CNodeKey extra = document_translation::copy_subtree(authored, authored, authored.first_child(queries), CStringView{ "redirected_queries" });
    TEST_EXPECT(test, extra.is_valid() && authored.append_child(queries, extra).succeeded());
    const schema::SSchemaAssemblyPlan plan{ schema::ESchemaAssembly::existing, schema::ESchemaOutput::runtime_data_block, 1u };
    const schema::SSchemaProcessSource inputs[3]{ { &authored } };
    schema::SSchemaProcessingDiagnostic process;
    CBakedDocumentBlock extra_bytes;
    schema::CBakedDataBlock extra_block;
    schema::CDataBlockView extra_view;
    TEST_EXPECT(test, schema::process_schema(plan, inputs, {}, extra_bytes, process) &&
        extra_block.adopt_local(std::move(extra_bytes), storage) && extra_view.bind(extra_block, {}, diagnostic));
    TEST_EXPECT(test, !platform_section(extra_view, result.provenance) && !validate_audit(extra_view, result.provenance));
    for (unsigned mutation = 0u; mutation < 9u; ++mutation)
    {
        CLiveDocument changed;
        TEST_EXPECT(test, document_translation::promote(exported.document(), changed));
        const CNodeKey instances = changed.object_child(changed.root(), CStringView{ "instances" });
        const CNodeKey headers = changed.object_child(instances, CStringView{ "PlatformReportHeader" });
        const CNodeKey header_instance = changed.object_child(headers, CStringView{ "report" });
        const CNodeKey header = changed.object_child(header_instance, CStringView{ "declaration" });
        const CNodeKey span = changed.object_child(header, CStringView{ "queries" });
        const CNodeKey types = changed.object_child(changed.root(), CStringView{ "types" });
        const CNodeKey structures = changed.object_child(types, CStringView{ "structures" });
        if (mutation == 0u)
        {
            // Even a structurally valid range redirected to a renamed collection rejects.
            const CNodeKey changed_data = changed.object_child(changed.root(), CStringView{ "data" });
            const CNodeKey group = changed.object_child(changed_data, CStringView{ "PlatformQueryResult" });
            TEST_EXPECT(test, changed.set_name(changed.first_child(group), CStringView{ "redirected" }));
            const CNodeKey target = changed.object_child(span, CStringView{ "collection" });
            TEST_EXPECT(test, changed.erase_payload(target) && changed.attach_payload(target, changed.create_string(CStringView{ "redirected" })).is_valid());
        }
        else if (mutation == 1u)
        {
            const CNodeKey original = changed.object_child(structures, CStringView{ "PlatformQueryResult" });
            const CNodeKey extra_type = document_translation::copy_subtree(changed, changed, original, CStringView{ "PlatformUnexpected" });
            TEST_EXPECT(test, extra_type && changed.append_child(structures, extra_type).succeeded());
        }
        else if ((mutation == 2u) || (mutation == 3u))
        {
            // Foreign declarations may not hide Platform values or references.
            const char* const fragment = (mutation == 2u) ?
                R"json({"ForeignWrapper":{"members":[{"stolen":{"type":"PlatformQueryResult"}}]}})json" :
                R"json({"ForeignWrapper":{"members":[{"stolen":{"type":{"kind":"span","element":"PlatformQueryResult"}}}]}})json";
            CLiveDocument addition;
            TEST_EXPECT(test, document_parser::parse({ reinterpret_cast<const std::uint8_t*>(fragment), std::strlen(fragment), 1u }, addition).accepted());
            const CNodeKey copied_type = document_translation::copy_subtree(changed, addition, addition.first_child(addition.root()), CStringView{ "ForeignWrapper" });
            TEST_EXPECT(test, copied_type && changed.append_child(structures, copied_type).succeeded());
        }
        else if ((mutation == 4u) || (mutation == 5u))
        {
            const CNodeKey field = changed.object_child(header, CStringView{ (mutation == 4u) ? "capture_id" : "schema_version" });
            TEST_EXPECT(test, changed.erase_payload(field) && changed.attach_payload(field, changed.create_unsigned_integer(999u)).is_valid());
        }
        else if ((mutation == 6u) || (mutation == 7u))
        {
            const CNodeKey field = changed.object_child(span, CStringView{ (mutation == 6u) ? "count" : "first" });
            TEST_EXPECT(test, changed.erase_payload(field) && changed.attach_payload(field, changed.create_unsigned_integer((mutation == 6u) ? 1u : 999u)).is_valid());
        }
        else
        {
            const CNodeKey second = document_translation::copy_subtree(changed, changed, header_instance, CStringView{ "extra_report" });
            TEST_EXPECT(test, second && changed.append_child(headers, second).succeeded());
        }
        const schema::SSchemaProcessSource changed_inputs[3]{ { &changed } };
        CBakedDocumentBlock changed_bytes;
        schema::CBakedDataBlock changed_block;
        schema::CDataBlockView changed_view;
        const bool constructed = schema::process_schema(plan, changed_inputs, {}, changed_bytes, process);
        TEST_EXPECT(test, constructed == (mutation != 7u));
        if (constructed)
        {
            TEST_EXPECT(test, changed_block.adopt_local(std::move(changed_bytes), storage) && changed_view.bind(changed_block, {}, diagnostic));
            TEST_EXPECT(test, !platform_section(changed_view, result.provenance) && !validate_audit(changed_view, result.provenance));
        }
    }
    TEST_EXPECT(test, schema::repack_data(view, {}, independent, diagnostic));
    view.clear();
    block.clear();
    TEST_EXPECT(test, view.bind(independent, {}, diagnostic) && platform_section(view, result.provenance) && validate_audit(view, result.provenance));
    TEST_EXPECT(test, view.value(view.find_collection(CStringView{ "PlatformQueryResult" }, CStringView{ "queries" }), 0u, row) &&
        view.member(row, CStringView{ "native_error" }, member) && view.bytes(member, bytes));
    std::uint32_t retained{};
    std::memcpy(&retained, bytes.data(), sizeof(retained));
    TEST_EXPECT(test, (retained == native) && (retained == 50u));
}

}   //  namespace audit_tests
