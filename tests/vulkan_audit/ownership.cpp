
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
#include "tests/vulkan_audit/baseline_platform.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include "framework/services/service_borrow.hpp"
#include "data_model/document_translation.hpp"
#include "data_model/document_copy.hpp"
#include <vector>
#include <cstdio>
#include <climits>
#include <limits>

namespace rendering::vulkan
{
struct SBaselineTestAccess
{
    static unsigned phase(const CBaseline& baseline) noexcept { return static_cast<unsigned>(baseline.m_phase); }
    static unsigned phase(const CAuditCapture& capture) noexcept { return 100u + static_cast<unsigned>(capture.m_phase); }
    static const char* name(const unsigned phase) noexcept
    {
        static constexpr const char* names[]{ "idle", "load", "loading", "validate_load", "dispose_load", "disposing_load",
            "after_load", "capture", "capturing", "validate_candidate", "compare", "adopt", "save", "saving",
            "dispose_save", "disposing_save", "finish", "result" };
        static_assert(std::extent_v<decltype(names)> == (static_cast<unsigned>(CBaseline::EPhase::result) + 1u));
        return (phase < std::extent_v<decltype(names)>) ? names[phase] : "capture boundary";
    }
    static void revision(CBaseline& baseline, const std::uint64_t revision) noexcept { baseline.m_revision = revision; }
    static void final_slot(CBaseline& baseline) noexcept { baseline.m_next_slot = CBaseline::k_last_slot - 8; }
    static void capture_correlation(CAuditCapture& capture) noexcept { capture.m_request.correlation = UINT64_MAX; }
};
}

namespace audit_tests
{
using namespace rendering::vulkan;
using namespace platform_report_v1;
SAccess controlled_access() noexcept;

static bool source_report(CBakedDocumentBlock& result, const std::uint64_t capture, const bool captured = false) noexcept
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
    if (!candidate.queries.push_back(q)) return false;
    if (captured)
    {
        h.discovery = PlatformDiscovery::captured;
        h.coverage = PlatformCoverage::complete;
        h.adapters = h.sources = h.displays = h.paths = h.mode_catalogues = {};
        h.native_calls = 4u;
        h.queries.count = 4u;
        for (std::size_t i = 0u; i < candidate.queries.size(); ++i)
        {
            PlatformQueryResult& row = candidate.queries[i];
            row.status = PlatformQueryStatus::success;
            row.reason = PlatformQueryReason::none;
            row.error_domain = PlatformErrorDomain::none;
            row.native_error = row.blocked_by_query_id = 0u;
            row.native_flags = 0x51u;
            row.attempts = row.call_count = 1u;
        }
        q = candidate.queries[0];
        q.id = 3u;
        q.kind = PlatformQueryKind::desktop_annotation;
        q.api = PlatformQueryApi::windows_gdi_devices;
        q.native_flags = 0u;
        if (!candidate.queries.push_back(q)) return false;
        q.id = 4u;
        q.kind = PlatformQueryKind::adapter_output_inventory;
        q.api = PlatformQueryApi::windows_dxgi;
        if (!candidate.queries.push_back(q)) return false;
    }
    return tests::compose_report(candidate, result);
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
    CBakedDocumentBlock disk;
    CByteBuffer loaded_file;
    bool baseline_fixture{}, captured_platform{}, save_failure{}, retained_save_asset{};
    unsigned load_case{}, loads{}, saves{}, file_disposals{}, file_disposal_busy{};
    unsigned refusal_asset{}, disposal_refusals{}, disposal_attempts{};
    unsigned partial_platform{};
    unsigned baseline_boundary{ UINT_MAX };
    bool boundary_prepare{}, boundary_hit{}, boundary_adopted{};
    std::uint64_t boundary_revision{};
    bool worker_lifecycle{};
    unsigned worker_markers{}, worker_retirements{};
    modules::SExecutionProgress worker_progress;

    modules::SExecutionNotification worker_link() const noexcept
    {
        modules::SExecutionNotification value;
        value.connection = { 71u };
        value.first = { 9u };
        value.peer = system_ids::ops::make_system_id(module_ids::rendering, thread_ids::rendering);
        value.pod_admission = connections::EPodAdmission::same_module_structural;
        return value;
    }
    void worker_event(const modules::EExecutionEvent event, const modules::SExecutionNotification notice = {})
    {
        modules::SInvocation invocation;
        invocation.event = event;
        invocation.notification = notice;
        TEST_EXPECT(test, (worker.dispatch(invocation, worker_progress) == modules::EExecutionStatus::success));
    }
    void start_worker()
    {
        worker_lifecycle = true;
        worker_event(modules::EExecutionEvent::start);
        modules::SExecutionNotification participation;
        participation.correlation = 0;
        participation.connection_status = connections::EStatus::success;
        worker_event(modules::EExecutionEvent::participation, participation);
        worker_event(modules::EExecutionEvent::connection_offered, worker_link());
        worker_event(modules::EExecutionEvent::connection_available, worker_link());
        TEST_EXPECT(test, worker_progress.ready);
    }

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
    static modules::ESubmission MV_STD_ABI_CALL post_intent(void* const cookie, const modules::SExecutionIntent& value) noexcept
    {
        SProbe& self = *static_cast<SProbe*>(cookie);
        if (value.kind == modules::SExecutionIntent::EKind::connection_quiescent) ++self.worker_retirements;
        return modules::ESubmission::accepted;
    }
    static inline const modules::SCommunicationV1 functions{ &post, &post_owner, &post_intent };
    template<typename T> void reply(const std::int32_t slot, const T& value)
    {
        replies.push_back(threading::make_pod_message(slot, value));
    }
    services::SFacilityGrant grant()
    {
        source = {};
        if (partial_platform)
        {
            platform::runtime::SReportCandidate candidate;
            const unsigned subsidiary = (partial_platform == 1u) ? 0u : ((partial_platform <= 5u) ? (partial_platform - 1u) : 5u);
            TEST_EXPECT(test, baseline_platform(candidate, subsidiary));
            candidate.header.capture_id = source_capture;
            if (partial_platform == 1u)
            {
                candidate.sources[0].gdi_current = {};
                candidate.sources[0].gdi_current.query_id = 11u;
                candidate.sources[0].gdi_current.known_fields = PlatformDesktopFields::depth;
                candidate.sources[0].gdi_current.bits_per_pixel = 32u;
            }
            else if (partial_platform == 6u)
            {
                candidate.queries[7].error_domain = PlatformErrorDomain::none;
                candidate.queries[7].native_error = 0u;
            }
            else if (partial_platform == 7u) candidate.queries[7].native_error = 0x80070005u;
            TEST_EXPECT(test, tests::compose_report(candidate, source));
        }
        else TEST_EXPECT(test, source_report(source, source_capture, captured_platform));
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
        if (worker_lifecycle)
        {
            modules::SExecutionNotification preparation;
            preparation.instance = context.instance;
            preparation.first = context.endpoint;
            preparation.preparation = 88u;
            worker_event(modules::EExecutionEvent::prepare_shutdown, preparation);
            TEST_EXPECT(test, (worker_progress.disposition == modules::EPreparationDisposition::pending));
        }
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
        if (worker_lifecycle && pod.is_payload_a<rendering::RequestsClosed>())
        {
            ++worker_markers;
            replies.push_back(pod);
        }
        else if (pod.copy_payload_to(peer))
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
            if (baseline_fixture && absent)
            {
                services::FacilityReadResult result;
                result.request = read.request;
                result.mode = services::EFacilityRead::current_data;
                result.status = services::EServiceStatus::not_ready;
                reply(slot, result);
                return;
            }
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
            if (dispose.asset == CAssetId{ refusal_asset })
            {
                ++disposal_attempts;
                if (disposal_refusals)
                {
                    --disposal_refusals;
                    reply(slot, AssetDisposeResult{ dispose.asset, EAssetStatus::allocation_failed });
                    return;
                }
            }
            if (baseline_fixture && ((dispose.asset == CAssetId{ 401u }) || (dispose.asset == CAssetId{ 402u })))
            {
                if (file_disposal_busy)
                {
                    --file_disposal_busy;
                    reply(slot, AssetDisposeResult{ dispose.asset, EAssetStatus::busy });
                    return;
                }
                if (loaded_file.size()) std::memset(loaded_file.data(), 0xdd, loaded_file.size());
                loaded_file = {};
                ++file_disposals;
                reply(slot, AssetDisposeResult{ dispose.asset, EAssetStatus::success });
                return;
            }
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
        if (baseline_fixture && owner.is_message_a<AssetLoadRequest>())
        {
            using namespace platform::filesystem;
            const AssetLoadRequest& request = *owner.owner().payload<AssetLoadRequest>();
            TEST_EXPECT(test, ((request.read_policy == EAssetReadPolicy::backing_file) && (request.format == EAssetFileFormat::raw) &&
                (request.alignment == 128u) && (request.maximum_input_bytes == (16u << 20u)) &&
                (std::strcmp(request.file.cstring(), "state:/controlled-baseline.bsd") == 0)));
            ++loads;
            AssetResult result;
            AssetFileDiagnostic diagnostic;
            if ((load_case == 0u) && disk.is_ready())
            {
                const CByteConstView bytes = static_cast<const CBakedDocumentBlock&>(disk).buffer_bytes();
                TEST_EXPECT(test, loaded_file.reallocate(bytes.size(), bytes.size(), 128u));
                std::memcpy(loaded_file.data(), bytes.data(), bytes.size());
                result.asset = CAssetId{ 401u };
                result.status = EAssetStatus::success;
                result.set_raw_view({ loaded_file.data(), loaded_file.size(), 128u });
            }
            else if (load_case == 1u)
            {
                diagnostic.validity = k_file_observed_known;
                result.set_file_diagnostic(diagnostic, EAssetStatus::empty_file);
            }
            else if (load_case == 2u)
            {
                diagnostic.validity = k_file_observed_known | k_file_allowed_known;
                diagnostic.operation = EFileOperation::size;
                diagnostic.observed_bytes = (16u << 20u) + 1u;
                diagnostic.allowed_bytes = 16u << 20u;
                result.set_file_diagnostic(diagnostic, EAssetStatus::limit_exceeded);
            }
            else if (load_case == 3u)
            {
                result.status = EAssetStatus::allocation_failed;
            }
            else if (load_case == 4u)
            {
                TEST_EXPECT(test, loaded_file.reallocate(81920u, 81920u, 128u));
                std::memset(loaded_file.data(), 0xcc, loaded_file.size());
                result.asset = CAssetId{ 401u };
                result.status = EAssetStatus::success;
                result.set_raw_view({ loaded_file.data(), loaded_file.size(), 128u });
            }
            else
            {
                diagnostic.operation = EFileOperation::open;
                diagnostic.domain = EFileErrorDomain::errno_value;
                diagnostic.native_error = 2u;
                diagnostic.validity = k_file_error_known;
                result.set_file_diagnostic(diagnostic, EAssetStatus::not_found);
            }
            reply(slot, result);
        }
        else if (baseline_fixture && owner.is_message_a<BakedAssetTransfer>())
        {
            BakedAssetTransfer& request = *owner.owner().payload<BakedAssetTransfer>();
            TEST_EXPECT(test, (request.save && (request.retention == EAssetRetention::discard) &&
                (request.settings.format == EAssetFileFormat::baked) &&
                (std::strcmp(request.storage.file.cstring(), "state:/controlled-baseline.bsd") == 0)));
            CBaselineReport checked;
            schema::SDataOperationDiagnostic diagnostic;
            TEST_EXPECT(test, (checked.open(request.storage.value.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid));
            TEST_EXPECT(test, baseline_usability(checked.view()).usable);
            ++saves;
            if (!save_failure) disk = std::move(request.storage.value);
            AssetResult result;
            result.status = save_failure ? EAssetStatus::write_failed : EAssetStatus::success;
            if (retained_save_asset) result.asset = CAssetId{ 402u };
            reply(slot, result);
        }
        else if (owner.is_message_a<modules::AcquireModuleDependencyRequest>())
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
            if (worker_lifecycle && message.is_payload_a<rendering::RequestsClosed>())
            {
                const modules::SExecutionNotification link = worker_link();
                modules::SInvocation invocation;
                invocation.event = modules::EExecutionEvent::message;
                invocation.message = &message;
                invocation.source = { connections::SSource::EKind::direct, link.peer, link.first, link.connection };
                TEST_EXPECT(test, (worker.dispatch(invocation, worker_progress) == modules::EExecutionStatus::success));
            }
            else if (message.is_payload_a<SMessage>()) TEST_EXPECT(test, prep.receive(message, false));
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
        const unsigned baseline_phase = SBaselineTestAccess::phase(prep.baseline());
        if (!boundary_hit && ((baseline_boundary == baseline_phase) ||
            ((baseline_phase == 8u) && (baseline_boundary == SBaselineTestAccess::phase(prep.audit())))))
        {
            boundary_hit = true;
            boundary_revision = prep.baseline().status().revision;
            boundary_adopted = boundary_revision > 1u;
            TEST_EXPECT(test, (prep.baseline().cancel(999u) == EAuditOutcome::not_pending));
            if (boundary_prepare) prepare();
            else TEST_EXPECT(test, (prep.baseline().cancel(1u) == EAuditOutcome::success));
            TEST_EXPECT(test, (prep.baseline().check({ 2u }) != EAuditOutcome::success));
        }
        bool continuation{};
        TEST_EXPECT(test, prep.audit().progress(prep, &dependency, continuation));
        TEST_EXPECT(test, prep.baseline().progress(continuation));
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

static bool finish_baseline(SProbe& probe, SBaselineResult& result, const unsigned cancel_at = UINT_MAX,
    const bool preparation = false)
{
    for (unsigned step = 0u; step < 20000u; ++step)
    {
        if (!probe.prep.baseline().pending()) return false;
        if (step == cancel_at)
        {
            if (preparation) probe.prepare();
            else TEST_EXPECT(probe.test, (probe.prep.baseline().cancel(1u) == EAuditOutcome::success));
        }
        probe.turn();
        TEST_EXPECT(probe.test, ((probe.prep.audit().capture({ 100000u }) == EAuditOutcome::busy) || probe.stopped));
        if (probe.prep.baseline().take_result(result))
        {
            TEST_EXPECT(probe.test, !probe.prep.baseline().take_result(result));
            return true;
        }
    }
    return false;
}

void baseline_owner_cases(tests::TTestContext& test, const unsigned group, const unsigned scenario_only)
{
    const unsigned first = (scenario_only < 9u) ? scenario_only : ((group == 0u) ? 0u : ((group == 1u) ? 3u : 7u));
    const unsigned end = (scenario_only < 9u) ? (scenario_only + 1u) : ((group == 0u) ? 3u : ((group == 1u) ? 7u : 9u));
    for (unsigned scenario = first; scenario < end; ++scenario)
    {
        std::printf("Baseline owner scenario %u\n", scenario);
        SProbe probe{ test };
        probe.baseline_fixture = true;
        probe.captured_platform = scenario != 2u;
        probe.save_failure = scenario == 1u;
        probe.retained_save_asset = scenario == 0u;
        probe.pressure = scenario == 0u;
        probe.file_disposal_busy = 3u;
        if ((scenario >= 3u) && (scenario <= 6u)) probe.load_case = scenario - 2u;
        CBaseline& baseline = probe.prep.baseline();
        TEST_EXPECT(test, baseline.configure(CStringView{ "state:/controlled-baseline.bsd" }));
        for (unsigned i = 0u; i < 3u; ++i) probe.turn();
        CBakedDocumentBlock empty;
        SBaselineStatus status;
        TEST_EXPECT(test, (!baseline.pending() && !baseline.status().ready && !baseline.read(empty, status) &&
            !probe.loads && !probe.saves && !probe.owner.has_owner() && probe.pods.empty()));
        TEST_EXPECT(test, (baseline.check({ 1u, {}, EDisplayMode::current }) == EAuditOutcome::success));
        TEST_EXPECT(test, !baseline.configure(CStringView{ "state:/different.bsd" }));
        TEST_EXPECT(test, (baseline.check({ 2u }) == EAuditOutcome::busy));
        TEST_EXPECT(test, (baseline.cancel(2u) == EAuditOutcome::not_pending));
        probe.turn();
        if (!probe.owner.has_owner()) probe.turn();
        TEST_EXPECT(test, (probe.owner.is_message_a<AssetLoadRequest>() && !probe.schema_requests && probe.pods.empty()));
        SBaselineResult initial;
        TEST_EXPECT(test, finish_baseline(probe, initial));
        TEST_EXPECT(test, (initial.adopted && initial.cleanup_complete && initial.usability.usable && initial.comparison.complete));
        if (!initial.adopted) continue;
        TEST_EXPECT(test, (probe.loads == 1u));
        const bool protected_file = (scenario == 4u) || (scenario == 5u);
        TEST_EXPECT(test, (probe.saves == (protected_file ? 0u : 1u)));
        TEST_EXPECT(test, (initial.save == (protected_file ? EBaselineSave::inhibited :
            ((scenario == 1u) ? EBaselineSave::failed : EBaselineSave::saved))));
        status = baseline.status();
        TEST_EXPECT(test, (status.ready && status.usable && (status.saved_equivalent == (!protected_file && (scenario != 1u)))));
        if (scenario == 6u)
        {
            TEST_EXPECT(test, ((initial.rejected_size == 81920u) && initial.rejected_truncated &&
                (initial.rejected.size() == (64u << 10u)) && (initial.rejected.data()[0] == 0xccu) && (probe.file_disposals == 1u)));
        }
        if (protected_file)
        {
            probe.load_case = 0u;
            TEST_EXPECT(test, (baseline.retry_save(2u, status.revision) == EAuditOutcome::success));
            SBaselineResult retry;
            TEST_EXPECT(test, (finish_baseline(probe, retry) && (retry.save == EBaselineSave::saved) &&
                (probe.loads == 2u) && (probe.saves == 1u) && (probe.schema_requests == 1u)));
        }
        if (scenario < 3u)
        {
            const std::uint64_t prior_revision = status.revision;
            TEST_EXPECT(test, (baseline.check({ 2u, {}, EDisplayMode::refresh }) == EAuditOutcome::success));
            SBaselineResult again;
            TEST_EXPECT(test, (finish_baseline(probe, again) && again.adopted && !again.comparison.has_changes));
            TEST_EXPECT(test, (again.comparison.has_unresolved == (scenario == 2u)));
            if (scenario == 0u)
            {
                TEST_EXPECT(test, ((again.save == EBaselineSave::saved_equivalent) && (probe.saves == 1u) && (probe.loads == 1u)));
            }
            else
            {
                TEST_EXPECT(test, (!baseline.status().saved_equivalent &&
                    (again.save == ((scenario == 1u) ? EBaselineSave::failed : EBaselineSave::unsaved))));
                TEST_EXPECT(test, (baseline.retry_save(3u, prior_revision) == EAuditOutcome::failed));
                probe.save_failure = false;
                const unsigned captures = probe.schema_requests;
                TEST_EXPECT(test, (baseline.retry_save(3u, baseline.status().revision) == EAuditOutcome::success));
                SBaselineResult retry;
                TEST_EXPECT(test, (finish_baseline(probe, retry) && (retry.save == EBaselineSave::saved) &&
                    baseline.status().saved_equivalent && (probe.schema_requests == captures)));
            }
        }
        if (scenario == 7u)
        {
            SProbe restarted{ test };
            restarted.baseline_fixture = restarted.captured_platform = true;
            restarted.disk = std::move(probe.disk);
            CBaseline& restored = restarted.prep.baseline();
            TEST_EXPECT(test, restored.configure(CStringView{ "state:/controlled-baseline.bsd" }));
            TEST_EXPECT(test, (restored.check({ 1u }) == EAuditOutcome::success));
            for (unsigned step = 0u; !restored.status().ready && (step < 100u); ++step) restarted.turn();
            CBakedDocumentBlock copy, live;
            SAuditProvenance live_provenance;
            TEST_EXPECT(test, (restored.read(copy, status) && (status.provenance.capture == initial.capture.provenance.capture) &&
                status.saved_equivalent && !restarted.schema_requests && !restarted.prep.audit().read_current(live, live_provenance) &&
                !restarted.prep.audit().live({ initial.capture.generation, 1u })));
            TEST_EXPECT(test, ((copy.buffer_bytes().size() == restarted.disk.buffer_bytes().size()) &&
                (std::memcmp(copy.buffer_bytes().data(), restarted.disk.buffer_bytes().data(), copy.buffer_bytes().size()) == 0)));
            TEST_EXPECT(test, (restored.cancel(1u) == EAuditOutcome::success));
            SBaselineResult cancelled;
            TEST_EXPECT(test, (finish_baseline(restarted, cancelled) && (cancelled.outcome == EAuditOutcome::cancelled) &&
                (restarted.file_disposals == 1u) && !restarted.saves && !restarted.schema_requests));
        }
        if (scenario == 8u)
        {
            const std::uint64_t prior = baseline.status().revision;
            probe.absent = true;
            TEST_EXPECT(test, (baseline.check({ 2u }) == EAuditOutcome::success));
            SBaselineResult partial;
            TEST_EXPECT(test, (finish_baseline(probe, partial) && partial.capture.published && !partial.adopted &&
                (baseline.status().revision == prior) && (probe.saves == 1u)));
        }
    }
}

void baseline_state_cases(tests::TTestContext& test)
{
    for (unsigned scenario = 0u; scenario < 4u; ++scenario)
    {
        std::printf("Baseline retained-state scenario %u\n", scenario);
        SProbe probe{ test };
        probe.baseline_fixture = true;
        probe.captured_platform = scenario != 3u;
        probe.provider_status_case = (scenario < 2u) ? (scenario + 1u) : 0u;
        probe.load_case = (scenario == 2u) ? 3u : 0u;
        CBaseline& baseline = probe.prep.baseline();
        TEST_EXPECT(test, baseline.configure(CStringView{ "state:/controlled-baseline.bsd" }));
        TEST_EXPECT(test, (baseline.check({ 1u }) == EAuditOutcome::success));
        SBaselineResult initial;
        TEST_EXPECT(test, (finish_baseline(probe, initial) && initial.usability.usable && initial.adopted));
        if (scenario < 2u)
        {
            TEST_EXPECT(test, (initial.save == EBaselineSave::saved));
            const auto& provider = initial.capture.provenance.provider_status;
            TEST_EXPECT(test, ((scenario == 0u) ?
                ((provider.last_update == platform::reports::ELastUpdate::failed) &&
                    (provider.completed_capture > initial.capture.provenance.platform.capture_id)) : provider.in_progress));
            continue;
        }
        schema::SDataOperationDiagnostic diagnostic;
        SBaselineStatus status;
        CBakedDocumentBlock adopted;
        TEST_EXPECT(test, baseline.read(adopted, status));
        if (scenario == 2u)
        {
            TEST_EXPECT(test, ((initial.save == EBaselineSave::inhibited) && !probe.saves));
            SProbe older{ test };
            older.baseline_fixture = true;
            TEST_EXPECT(test, older.prep.baseline().configure(CStringView{ "state:/controlled-baseline.bsd" }));
            TEST_EXPECT(test, (older.prep.baseline().check({ 1u }) == EAuditOutcome::success));
            SBaselineResult saved;
            TEST_EXPECT(test, (finish_baseline(older, saved) && (saved.save == EBaselineSave::saved)));
            probe.disk = std::move(older.disk);
            probe.load_case = 0u;
            const unsigned captures = probe.schema_requests;
            TEST_EXPECT(test, (baseline.retry_save(2u, status.revision) == EAuditOutcome::success));
            SBaselineResult retried;
            TEST_EXPECT(test, (finish_baseline(probe, retried) && (retried.save == EBaselineSave::saved) &&
                (baseline.status().revision == status.revision) && (probe.schema_requests == captures) && (probe.loads == 2u)));
            TEST_EXPECT(test, ((adopted.buffer_bytes().size() == probe.disk.buffer_bytes().size()) &&
                (std::memcmp(adopted.buffer_bytes().data(), probe.disk.buffer_bytes().data(), adopted.buffer_bytes().size()) == 0)));
            continue;
        }
        CBakedDocumentBlock old_disk;
        TEST_EXPECT(test, copy_audit_block(probe.disk.buffer_bytes().const_view(), old_disk, diagnostic));
        probe.captured_platform = probe.save_failure = true;
        TEST_EXPECT(test, (baseline.check({ 2u }) == EAuditOutcome::success));
        SBaselineResult failed;
        TEST_EXPECT(test, (finish_baseline(probe, failed) && failed.adopted && failed.comparison.has_changes &&
            (failed.save == EBaselineSave::failed) && !baseline.status().saved_equivalent));
        TEST_EXPECT(test, ((old_disk.buffer_bytes().size() == probe.disk.buffer_bytes().size()) &&
            (std::memcmp(old_disk.buffer_bytes().data(), probe.disk.buffer_bytes().data(), old_disk.buffer_bytes().size()) == 0)));
        const std::uint64_t revision = baseline.status().revision;
        TEST_EXPECT(test, ((baseline.retry_save(3u, revision) == EAuditOutcome::success) &&
            (baseline.cancel(3u) == EAuditOutcome::success)));
        SBaselineResult cancelled;
        TEST_EXPECT(test, (finish_baseline(probe, cancelled) && (cancelled.outcome == EAuditOutcome::cancelled) &&
            (cancelled.save == EBaselineSave::unsaved) && (probe.saves == 2u) && (baseline.status().revision == revision)));
        probe.save_failure = false;
        TEST_EXPECT(test, (baseline.retry_save(4u, revision) == EAuditOutcome::success));
        SBaselineResult retried;
        TEST_EXPECT(test, (finish_baseline(probe, retried) && (retried.save == EBaselineSave::saved)));
    }
}

void baseline_boundary_cases(tests::TTestContext& test, const unsigned group)
{
    SProbe seed{ test };
    seed.baseline_fixture = true;
    TEST_EXPECT(test, seed.prep.baseline().configure(CStringView{ "state:/controlled-baseline.bsd" }));
    TEST_EXPECT(test, (seed.prep.baseline().check({ 1u }) == EAuditOutcome::success));
    SBaselineResult saved;
    TEST_EXPECT(test, (finish_baseline(seed, saved) && (saved.save == EBaselineSave::saved)));
    if (!seed.disk.is_ready()) return;
    static constexpr unsigned capture_boundaries[]{ 104u, 105u, 106u, 112u, 113u, 114u, 115u, 117u,
        122u, 123u, 124u, 125u, 126u, 127u };
    const bool capture = group >= 8u;
    const bool preparation = capture ? (group >= 12u) : (group >= 4u);
    const unsigned first = (group & 3u) << 2u;
    const unsigned count = capture ? std::min(4u, (static_cast<unsigned>(std::extent_v<decltype(capture_boundaries)>) - first)) : 4u;
    for (unsigned i = first; i < (first + count); ++i)
    {
        const unsigned boundary = capture ? capture_boundaries[i] : (i + 1u);
        std::printf("Baseline %s boundary %u %s\n", preparation ? "preparation" : "cancel", boundary, SBaselineTestAccess::name(boundary));
        SProbe probe{ test };
        probe.baseline_fixture = probe.captured_platform = probe.retained_save_asset = probe.pressure = true;
        probe.release_busy = probe.disposal_busy = probe.file_disposal_busy = 2u;
        probe.baseline_boundary = boundary;
        probe.boundary_prepare = preparation;
        schema::SDataOperationDiagnostic diagnostic;
        TEST_EXPECT(test, copy_audit_block(seed.disk.buffer_bytes().const_view(), probe.disk, diagnostic));
        CBaseline& baseline = probe.prep.baseline();
        TEST_EXPECT(test, baseline.configure(CStringView{ "state:/controlled-baseline.bsd" }));
        TEST_EXPECT(test, (baseline.check({ 1u }) == EAuditOutcome::success));
        SBaselineResult terminal;
        TEST_EXPECT(test, finish_baseline(probe, terminal));
        TEST_EXPECT(test, (probe.boundary_hit && terminal.cleanup_complete && (terminal.outcome == EAuditOutcome::cancelled)));
        TEST_EXPECT(test, ((baseline.status().revision == probe.boundary_revision) && (terminal.adopted == probe.boundary_adopted)));
        TEST_EXPECT(test, (!probe.new_after_stop && !probe.after_closed && !probe.loaded_file.is_ready()));
        if (terminal.save_admitted)
        {
            TEST_EXPECT(test, ((terminal.save == EBaselineSave::saved) && (probe.saves == 1u) && baseline.status().saved_equivalent));
        }
        else TEST_EXPECT(test, !probe.saves);
        TEST_EXPECT(test, (baseline.cancel(1u) == EAuditOutcome::not_pending));
        if (preparation)
        {
            TEST_EXPECT(test, (baseline.check({ 2u }) == EAuditOutcome::cancelled));
        }
    }
}

void baseline_disposal_cases(tests::TTestContext& test, const unsigned group)
{
    const unsigned target = group % 3u;
    SProbe probe{ test };
    probe.baseline_fixture = probe.captured_platform = probe.pressure = true;
    probe.load_case = target ? 0u : 4u;
    probe.retained_save_asset = target == 1u;
    probe.refusal_asset = (target == 0u) ? 401u : ((target == 1u) ? 402u : 201u);
    probe.disposal_refusals = 3u;
    if ((group >= 3u) && (group < 6u)) probe.start_worker();
    CBaseline& baseline = probe.prep.baseline();
    TEST_EXPECT(test, baseline.configure(CStringView{ "state:/controlled-baseline.bsd" }));
    TEST_EXPECT(test, (baseline.check({ 1u }) == EAuditOutcome::success));
    unsigned refusals{};
    bool terminal{};
    SBaselineResult result;
    for (unsigned step = 0u; !terminal && (step < 2000u); ++step)
    {
        AssetDisposeResult disposal;
        if (!probe.replies.empty() && probe.replies.front().copy_payload_to(disposal) &&
            (disposal.status == EAssetStatus::allocation_failed))
        {
            const threading::CErasedPodMsg exact = probe.replies.front();
            probe.replies.erase(probe.replies.begin());
            const unsigned owner_phase = SBaselineTestAccess::phase(baseline);
            const unsigned capture_phase = SBaselineTestAccess::phase(probe.prep.audit());
            const std::int32_t slot = exact.query_async_slot();
            bool handled{};
            TEST_EXPECT(test, !probe.prep.host(threading::make_pod_message((slot + 1), disposal), handled));
            AssetDisposeResult wrong = disposal;
            wrong.asset = CAssetId{ 999u };
            TEST_EXPECT(test, !probe.prep.host(threading::make_pod_message(slot, wrong), handled));
            TEST_EXPECT(test, ((SBaselineTestAccess::phase(baseline) == owner_phase) &&
                (SBaselineTestAccess::phase(probe.prep.audit()) == capture_phase)));
            if (!refusals)
            {
                if (group >= 3u) probe.prepare();
                else TEST_EXPECT(test, (baseline.cancel(1u) == EAuditOutcome::success));
                if (group >= 6u)
                {
                    for (unsigned invalid = 0u; invalid < 4u; ++invalid)
                    {
                        modules::SInvocation invocation;
                        invocation.event = modules::EExecutionEvent::message;
                        invocation.message = &exact;
                        invocation.source.kind = connections::SSource::EKind::host;
                        invocation.source.address = system_ids::host;
                        if (invalid == 0u) invocation.source.address = probe.context.address;
                        else if (invalid == 1u) invocation.source.endpoint = { 10u };
                        else if (invalid == 2u) invocation.source.connection = { 71u };
                        else invocation.source.kind = connections::SSource::EKind::direct;
                        modules::SExecutionProgress progress;
                        const modules::EExecutionStatus expected = invalid ? modules::EExecutionStatus::success : modules::EExecutionStatus::failed;
                        TEST_EXPECT(test, (probe.worker.dispatch(invocation, progress) == expected));
                        TEST_EXPECT(test, ((SBaselineTestAccess::phase(baseline) == owner_phase) &&
                            (SBaselineTestAccess::phase(probe.prep.audit()) == capture_phase)));
                    }
                }
            }
            SBaselineResult premature;
            TEST_EXPECT(test, (baseline.pending() && probe.prep.pending() && !baseline.take_result(premature)));
            if (target == 0u) TEST_EXPECT(test, probe.loaded_file.is_ready());
            if (target == 2u) TEST_EXPECT(test, (probe.released_output && !probe.disposed));
            const bool accepted = probe.prep.host(exact, handled);
            TEST_EXPECT(test, (accepted && handled));
            ++refusals;
            if (!accepted)
            {
                // Failed-reproduction cleanup only: the old implementation is
                // still waiting for this exact slot. Do not leave fake backing
                // outstanding merely to record the missing refusal transition.
                std::printf("Baseline disposal refusal not consumed; synthetic test cleanup\n");
                disposal.status = EAssetStatus::success;
                TEST_EXPECT(test, probe.prep.host(threading::make_pod_message(slot, disposal), handled));
            }
            else
            {
                probe.busy = true;
                for (unsigned held = 0u; held < 3u; ++held)
                {
                    probe.turn();
                    TEST_EXPECT(test, (baseline.pending() && probe.prep.pending() && !baseline.take_result(premature)));
                    if (probe.worker_lifecycle)
                    {
                        probe.worker_event(modules::EExecutionEvent::service_async);
                        TEST_EXPECT(test, ((probe.worker_progress.disposition == modules::EPreparationDisposition::pending) &&
                            !probe.worker_progress.work_complete && !probe.worker_retirements));
                    }
                }
                probe.busy = false;
                if (probe.worker_lifecycle) probe.worker_event(modules::EExecutionEvent::service_async);
            }
        }
        probe.turn();
        terminal = baseline.take_result(result);
    }
    TEST_EXPECT(test, (terminal && (refusals == 3u) && (probe.disposal_attempts == 4u)));
    TEST_EXPECT(test, (result.cleanup_complete && (result.outcome == EAuditOutcome::cancelled)));
    TEST_EXPECT(test, (!baseline.pending() && !baseline.take_result(result) && !probe.new_after_stop && !probe.after_closed));
    TEST_EXPECT(test, ((target == 1u) ? ((result.save == EBaselineSave::saved) && (probe.saves == 1u)) : !probe.saves));
    if (target == 0u) TEST_EXPECT(test, ((probe.file_disposals == 1u) && !probe.loaded_file.is_ready()));
    if (target == 2u) TEST_EXPECT(test, (probe.released_output && probe.disposed));
    if (group >= 3u) TEST_EXPECT(test, (baseline.check({ 2u }) == EAuditOutcome::cancelled));
    if (probe.worker_lifecycle)
    {
        for (unsigned step = 0u; (step < 100u) && (probe.prep.pending() || !probe.pods.empty() || !probe.replies.empty()); ++step)
        {
            probe.turn();
        }
        probe.worker_event(modules::EExecutionEvent::service_async);
        TEST_EXPECT(test, ((probe.worker_progress.disposition == modules::EPreparationDisposition::complete) &&
            !probe.prep.pending() && (probe.worker_markers == 1u) && !probe.worker_retirements));
        probe.worker_event(modules::EExecutionEvent::stop);
        TEST_EXPECT(test, probe.worker_progress.work_complete);
        probe.worker_event(modules::EExecutionEvent::connection_closing, probe.worker_link());
        TEST_EXPECT(test, (probe.worker_retirements == 1u));
        probe.worker_event(modules::EExecutionEvent::connection_retired, probe.worker_link());
        TEST_EXPECT(test, (probe.prep.control(EControl::ensure, 0u, {}) == EOutcome::cancelled));
    }
    std::printf("Baseline disposal target %u group %u authenticated refusals %u attempts %u\n", probe.refusal_asset, group, refusals, probe.disposal_attempts);
}

void baseline_retained_cases(tests::TTestContext& test, const unsigned group)
{
    SProbe probe{ test };
    probe.baseline_fixture = probe.captured_platform = true;
    CBaseline& baseline = probe.prep.baseline();
    TEST_EXPECT(test, baseline.configure(CStringView{ "state:/controlled-baseline.bsd" }));
    TEST_EXPECT(test, (baseline.check({ 1u }) == EAuditOutcome::success));
    SBaselineResult initial;
    TEST_EXPECT(test, (finish_baseline(probe, initial) && initial.adopted && initial.usability.usable && (probe.saves == 1u)));
    CBakedDocumentBlock before;
    SBaselineStatus status;
    TEST_EXPECT(test, baseline.read(before, status));
    const std::uint64_t revision = status.revision;
    probe.partial_platform = group + 1u;
    TEST_EXPECT(test, (baseline.check({ 2u, {}, EDisplayMode::refresh }) == EAuditOutcome::success));
    SBaselineResult refused;
    TEST_EXPECT(test, (finish_baseline(probe, refused) && !refused.adopted && !refused.usability.usable &&
        refused.comparison.complete && refused.comparison.has_unresolved && refused.cleanup_complete));
    CBakedDocumentBlock after;
    TEST_EXPECT(test, baseline.read(after, status));
    TEST_EXPECT(test, ((status.revision == revision) && status.saved_equivalent && status.usable &&
        (probe.saves == 1u) && (probe.schema_requests == 2u)));
    const CByteConstView expected = before.buffer_bytes().const_view();
    for (const CByteConstView actual : { after.buffer_bytes().const_view(), probe.disk.buffer_bytes().const_view() })
    {
        TEST_EXPECT(test, ((actual.size() == expected.size()) && (std::memcmp(actual.data(), expected.data(), expected.size()) == 0)));
    }
    TEST_EXPECT(test, (baseline.retry_save(3u, revision) == EAuditOutcome::success));
    SBaselineResult retry;
    TEST_EXPECT(test, (finish_baseline(probe, retry) && (retry.save == EBaselineSave::saved_equivalent) &&
        (probe.saves == 1u) && (probe.schema_requests == 2u)));
    std::printf("Baseline retained required/provenance case %u revision %llu saves %u\n", group,
        static_cast<unsigned long long>(revision), probe.saves);
}

void baseline_counter_cases(tests::TTestContext& test)
{
    for (unsigned scenario = 0u; scenario < 4u; ++scenario)
    {
        SProbe probe{ test };
        probe.baseline_fixture = probe.captured_platform = true;
        CBaseline& baseline = probe.prep.baseline();
        for (const char* const invalid : { "native:/escape.bsd", "state:/../escape.bsd", "state:/", "D:\\escape.bsd", "state:relative.bsd" })
        {
            TEST_EXPECT(test, !baseline.configure(CStringView{ invalid }));
        }
        TEST_EXPECT(test, baseline.configure(CStringView{ "state:/controlled-baseline.bsd" }));
        if (scenario == 0u)
        {
            SBaselineTestAccess::final_slot(baseline);
            TEST_EXPECT(test, (baseline.check({ 1u }) == EAuditOutcome::exhausted));
            TEST_EXPECT(test, (!baseline.pending() && !probe.loads && !probe.saves));
            continue;
        }
        if (scenario == 1u) SBaselineTestAccess::revision(baseline, UINT64_MAX);
        if (scenario == 2u) SBaselineTestAccess::capture_correlation(probe.prep.audit());
        const std::uint64_t correlation = (scenario == 3u) ? UINT64_MAX : 1u;
        TEST_EXPECT(test, (baseline.check({ correlation }) == EAuditOutcome::success));
        SBaselineResult result;
        TEST_EXPECT(test, finish_baseline(probe, result));
        if (scenario < 3u)
        {
            TEST_EXPECT(test, ((result.outcome == EAuditOutcome::exhausted) && !result.adopted && !probe.saves));
        }
        else
        {
            TEST_EXPECT(test, (result.adopted && (baseline.check({ 1u }) == EAuditOutcome::failed) &&
                (baseline.check({ UINT64_MAX }) == EAuditOutcome::failed)));
        }
    }
}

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
