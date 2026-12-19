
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
#include "rendering/runtime/render_prep.hpp"
#include "tests/support/report_fixture.hpp"
#include "tests/support/test_scopes.hpp"
#include "tests/support/test_allocator.hpp"
#include "tests/environment/test_environment.hpp"
#include "tests/environment/test_paths.hpp"
#include "foundation/platform/filesystem/file.hpp"
#include "tests/vulkan_audit/baseline_platform.hpp"
#include "tests/vulkan_audit/session_controlled.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include "framework/services/service_borrow.hpp"
#include "platform/threading/awake_clock.hpp"
#include "data_model/document_translation.hpp"
#include "data_model/document_copy.hpp"
#include <vector>
#include <cstdio>
#include <climits>
#include <limits>
#include <thread>
#include <chrono>

namespace device_tests
{
PFN_vkGetInstanceProcAddr controlled_dispatch(tests::TTestContext& test) noexcept;
unsigned created_devices() noexcept;
unsigned destroyed_devices() noexcept;
void fail_creation(const bool fail) noexcept;
void lose_surface(const bool lost) noexcept;
unsigned support_calls() noexcept;
unsigned dependent_calls() noexcept;
void surface_support(const std::uint32_t family, const bool malformed) noexcept;
void exclude_first_device() noexcept;
void presentation_setup() noexcept;
void headless_setup() noexcept;
void session_capability(const unsigned variant) noexcept;
void zero_surface_extent(const bool zero) noexcept;
void pipeline_dispatch(const PFN_vkGetDeviceProcAddr resolver) noexcept;
}

namespace pipeline_tests
{
bool inputs(CBakedDocumentBlock& backing, bundle::CBundleView& sources, shader::CCompileRequest& request);
PFN_vkGetDeviceProcAddr controlled_native(tests::TTestContext& test) noexcept;
bool compute_inputs(CBakedDocumentBlock& backing, bundle::CBundleView& sources, shader::CCompileRequest& request);
unsigned live_native_children() noexcept;
unsigned native_calls() noexcept;
void fail_next_native() noexcept;
void hold_native_callback() noexcept;
bool native_callback_entered() noexcept;
void release_native_callback() noexcept;
}

namespace compute_tests
{
PFN_vkGetDeviceProcAddr peer_native(tests::TTestContext& test,
    const PFN_vkGetDeviceProcAddr fallback, const bool graphics_calls = false) noexcept;
std::uint32_t peer_submits() noexcept;
std::uint32_t peer_dispatches() noexcept;
std::uint32_t peer_live() noexcept;
void peer_hold(const bool hold) noexcept;
void peer_partial_map() noexcept;
void peer_noncoherent() noexcept;
void peer_mismatch(const std::uint32_t word) noexcept;
void peer_graphics_calls(const bool graphics_calls) noexcept;
void peer_unknown_status() noexcept;
rendering::vulkan::SComputeSetup retained_setup(tests::TTestContext& test,
    const rendering::vulkan::SDeviceAccess& access) noexcept;
bool retained_live() noexcept;
}

//==============================================================================
//  Test access to RenderPrep and Vulkan peers
//==============================================================================

namespace rendering
{
struct SRenderPrepTestAccess
{
    static CResourceRequests& requests(CRenderPrep& prep) noexcept { return prep.m_requests; }
};
}

namespace rendering::vulkan
{
struct SComputeTestAccess
{
    static SComputeMessage tuple(const CComputePrep& prep) noexcept { return prep.m_tuple; }
    static SComputeStart start(const CComputePrep& prep) noexcept { return prep.m_start; }
    static bool cleanup(const CComputePrep& prep) noexcept { return prep.m_phase == CComputePrep::EPhase::cleanup; }
    static unsigned buffer_step(const CComputePrep& prep) noexcept
    {
        return static_cast<unsigned>(prep.m_buffer.m_step);
    }
    static const SComputeReport& report(const CComputePrep& prep) noexcept { return prep.m_report; }
    static bool result_ready(const CComputePrep& prep) noexcept
    {
        return (prep.m_phase == CComputePrep::EPhase::result) && !prep.m_consumed;
    }
    static bool inject_retained_native(CComputeOwner& owner, const SComputeSetup& setup) noexcept
    {
        owner.m_result.instance = setup.access.instance;
        owner.m_result.device = setup.access.generation;
        owner.m_result.operation = owner.m_result.resource =
            owner.m_result.buffer_grant = 1u;
        if (!owner.m_native.begin(setup, owner.m_result))
        {
            return false;
        }
        for (std::uint64_t step = 1u; !owner.m_native.retained() && (step < 128u); ++step)
        {
            bool continuation{};
            if (!owner.m_native.advance((step * 1000000u), UINT64_MAX, continuation))
            {
                return false;
            }
        }
        owner.m_reserved = true;
        owner.m_phase = CComputeOwner::EPhase::retained;
        return owner.m_native.retained() && owner.native_pending() &&
            (owner.m_result.outcome == EComputeOutcome::retained) &&
            (owner.m_result.first_call == EComputeCall::fence_status) &&
            (owner.m_result.submissions == 1u) && !owner.m_result.completions &&
            !owner.m_result.buffer_use_quiescent && !owner.m_result.execution_cleanup_complete;
    }
    static std::int32_t slot(const CComputePrep& prep) noexcept { return prep.m_slot; }
    static void limits(tests::TTestContext& test, CComputePrep& prep,
        const std::uint64_t resource, const SDeviceRequest& request)
    {
        const std::int64_t saved_slot = prep.m_next_slot;
        const std::uint64_t saved_operation = prep.m_next_operation;
        prep.m_next_slot = static_cast<std::int64_t>(INT32_MAX) + 1;
        TEST_EXPECT(test, prep.start(resource, request) == EComputeOutcome::exhausted);
        prep.m_next_slot = saved_slot;
        prep.m_next_operation = UINT64_MAX;
        TEST_EXPECT(test, prep.start(resource, request) == EComputeOutcome::exhausted);
        prep.m_next_operation = saved_operation;
        TEST_EXPECT(test, !prep.pending());
    }
};

struct SSessionTestAccess
{
    static SSessionMessage start(const CSessionPrep& session) noexcept
    {
        SSessionMessage message = session.m_tuple;
        message.descriptor = &session.m_request;
        message.descriptor_size = sizeof(session.m_request);
        return message;
    }
    static std::int32_t slot(const CSessionPrep& session) noexcept { return session.m_slot; }
    static bool refresh_paused(const CSessionOwner& session) noexcept
    {
        return session.m_refresh && (session.m_phase == CSessionOwner::EPhase::observe) &&
            session.m_wait_revision && (session.m_wait_revision == session.m_binding.revision);
    }
    static bool outdated_paused(const CSessionOwner& session) noexcept
    {
        return session.m_paused_outdated && session.m_wait_revision;
    }
    static bool before_submit(const CSessionOwner& session) noexcept
    {
        return session.m_native.m_step == CSessionNative::EStep::submit;
    }
    static bool before_present(const CSessionOwner& session) noexcept
    {
        return session.m_native.m_step == CSessionNative::EStep::reset_present;
    }
    static bool ready_to_publish(const CSessionPrep& session) noexcept { return session.m_phase == CSessionPrep::EPhase::send; }
    static bool querying(const CSessionOwner& session) noexcept { return session.m_phase == CSessionOwner::EPhase::query; }
    static void observation_deadline(CSessionOwner& session, const std::uint64_t deadline) noexcept
    {
        session.m_poll_deadline = deadline;
    }
#if MV_PLATFORM_LINUX
    static void sample_wake(tests::TTestContext& test, CSessionOwner& session)
    {
        std::uint64_t now{};
        TEST_EXPECT(test, (platform::threading::query_awake_nanoseconds(now).code == platform::threading::EWaitError::none));
        TEST_EXPECT(test, ((session.m_sample_due == UINT64_MAX) && (session.m_poll_deadline == UINT64_MAX)));
        session.m_sample_due = now;
        TEST_EXPECT(test, (session.next_wake() == 0u));
        session.m_poll_deadline = now + 1000000000u;
        bool continuation{};
        TEST_EXPECT(test, (session.progress(continuation) && !continuation && (session.m_sample_due == now)));
        const std::uint64_t delay = session.next_wake();
        TEST_EXPECT(test, (delay && (delay <= 1000000000u)));
        session.m_poll_deadline = UINT64_MAX;
        TEST_EXPECT(test, (session.next_wake() == 0u));
        session.m_sample_due = UINT64_MAX;
    }
#endif
    static const SSessionResult& result(const CSessionOwner& session) noexcept { return session.m_result; }
    static void exhaust_swapchains(CSessionOwner& session) noexcept { session.m_next_generation = UINT64_MAX; }
    static void limits(tests::TTestContext& test, CSessionPrep& session, const SDeviceRequest& request, const std::uint64_t resource)
    {
        const std::int64_t slot = session.m_next_slot;
        const std::uint64_t correlation = session.m_next_session;
        session.m_next_slot = static_cast<std::int64_t>(INT32_MAX) + 1;
        TEST_EXPECT(test, (session.start(resource, request, 1u) == ESessionOutcome::exhausted));
        session.m_next_slot = slot;
        session.m_next_session = UINT64_MAX;
        TEST_EXPECT(test, (session.start(resource, request, 1u) == ESessionOutcome::exhausted));
        session.m_next_session = correlation;
        TEST_EXPECT(test, !session.pending());
    }
    static bool inject_retained_native(CSessionOwner& session, const SSessionSetup& setup) noexcept
    {
        session.m_result.instance = setup.access.instance;
        session.m_result.device = setup.access.generation;
        session.m_result.session = session.m_result.resource = session.m_result.swapchain_generation = 1u;
        // Isolate the native-parent predicate. This case has no pipeline,
        // protected-use pin or published session descriptor.
        if (!session.m_native.begin(setup, session.m_result))
        {
            return false;
        }
        for (std::uint64_t step = 1u; !session.m_native.retained() && (step < 128u); ++step)
        {
            bool immediate{};
            if (!session.m_native.progress((step * 1000000u), true, immediate))
            {
                return false;
            }
        }
        session.m_closed = true;
        session.m_phase = CSessionOwner::EPhase::native;
        return session.m_native.retained() && session.native_pending() && !session.m_pin;
    }
};

struct SPipelineTestAccess
{
    static const void* stage(const CPipelinePrep& prep) noexcept
    {
        return prep.m_job ? &*prep.m_job : nullptr;
    }
    static std::size_t stage_bytes(const memory::CMemoryContext& context) noexcept
    {
        const std::size_t alignment = context.condition_alignment(memory::t_default_align<CPipelinePrep::SStage>());
        return context.condition_bytes(alignment, sizeof(CPipelinePrep::SStage));
    }
    static bool finishing(const CPipelinePrep& prep) noexcept
    {
        return prep.m_phase == CPipelinePrep::EPhase::finish;
    }
    static bool ensuring(const CPipelinePrep& prep) noexcept
    {
        return prep.m_phase == CPipelinePrep::EPhase::ensuring;
    }
    static bool received_cancel(const CPipelinePrep& prep) noexcept
    {
        return (prep.m_device_result.instance == 1u) && (prep.m_device_result.operation == EControl::ensure) &&
            (prep.m_device_result.failure.outcome == EDeviceOutcome::cancelled);
    }
    static std::int32_t resource_slot(const CPipelineConsumer& consumer, const std::uint64_t resource) noexcept
    {
        for (const auto& record : consumer.m_records)
        {
            if (record.tuple.identity == resource)
            {
                return record.slot;
            }
        }
        return -1;
    }
};

struct SDevicePeerTestAccess
{
    static bool waiting(const CDevicePrep& prep) noexcept
    {
        return prep.m_control_phase == CDevicePrep::EControlPhase::waiting;
    }
    static bool discovering(const CDevicePrep& prep) noexcept
    {
        return prep.m_control_phase == CDevicePrep::EControlPhase::discovering;
    }
    static bool selecting(const COwnerPeer& owner) noexcept { return owner.m_devices.m_selection.reading(); }
    static bool awaiting_grant(const CDevicePrep& prep) noexcept
    {
        return prep.m_access_phase == CDevicePrep::EAccessPhase::waiting;
    }
    static bool access_idle(const CDevicePrep& prep) noexcept
    {
        return prep.m_access_phase == CDevicePrep::EAccessPhase::idle;
    }
    static bool draining(const COwnerPeer& owner) noexcept { return owner.m_devices.m_phase == CDeviceOwner::EPhase::drain; }
    static bool grant_exposed(const COwnerPeer& owner) noexcept { return owner.m_devices.m_grant_exposed; }
    static std::uint64_t grant(const COwnerPeer& owner) noexcept { return owner.m_devices.m_grant; }
    static bool result_exposed(const COwnerPeer& owner) noexcept { return owner.m_devices.m_result_exposed; }
    static const SDeviceResult& result(const COwnerPeer& owner) noexcept { return owner.m_devices.m_result; }
    static bool live(const COwnerPeer& owner) noexcept { return owner.m_devices.m_device.live(); }
    static CSessionOwner& session(COwnerPeer& owner) noexcept { return owner.m_devices.session(); }
    static CComputeOwner& compute(COwnerPeer& owner) noexcept { return owner.m_devices.compute(); }
    static bool workload(const COwnerPeer& owner, const EPipelineKind kind) noexcept
    {
        return owner.m_devices.m_workload_reserved && (owner.m_devices.m_workload_kind == kind);
    }
    static bool reserve(COwnerPeer& owner, const EPipelineKind kind) noexcept
    {
        return owner.m_devices.reserve_workload(kind);
    }
    static void release(COwnerPeer& owner, const EPipelineKind kind) noexcept
    {
        owner.m_devices.release_workload(kind);
    }
    static rendering::CPlatformDependency& dependency(COwnerPeer& owner) noexcept { return *owner.m_devices.m_dependency; }
    static bool preflight(const COwnerPeer& owner) noexcept { return owner.m_devices.m_phase == CDeviceOwner::EPhase::preflight; }
    static bool result_pending(const COwnerPeer& owner) noexcept
    {
        return (owner.m_devices.m_phase == CDeviceOwner::EPhase::result) && !owner.m_devices.m_result_exposed;
    }
    static bool grant_closing(const COwnerPeer& owner) noexcept { return owner.m_devices.m_grant_closing; }
    static bool candidate_created(const COwnerPeer& owner) noexcept { return owner.m_devices.m_phase == CDeviceOwner::EPhase::created; }
    static const CWindowSession& window(const COwnerPeer& owner) noexcept { return owner.m_devices.m_window; }
    static void close_window(COwnerPeer& owner) noexcept { owner.m_devices.m_window.close(); }
    static bool reselecting(const COwnerPeer& owner) noexcept
    {
        return owner.m_devices.m_committed && (owner.m_devices.m_phase == CDeviceOwner::EPhase::select);
    }
    static void exhaust_device_generation(COwnerPeer& owner) noexcept
    {
        owner.m_devices.m_next_generation = UINT64_MAX;
    }
    static bool stale_target(const COwnerPeer& owner, const unsigned scenario) noexcept
    {
        const CDeviceOwner& devices = owner.m_devices;
        if (scenario == 41u)
        {
            return devices.m_phase == CDeviceOwner::EPhase::recheck;
        }
        if (scenario == 42u)
        {
            return (devices.m_phase == CDeviceOwner::EPhase::rechecking) && devices.m_recheck.finished();
        }
        return devices.m_phase == CDeviceOwner::EPhase::create;
    }
    static bool invalidate_target(COwnerPeer& owner, const unsigned scenario) noexcept
    {
        CDeviceOwner& devices = owner.m_devices;
        if (scenario == 42u)
        {
            // Retire after the last query returns, before its evidence is consumed.
            return devices.m_recheck.failure().has_native && devices.m_window.retire_surface();
        }
        ++devices.m_plan.binding.surface;
        return true;
    }
    static bool surface_rechecking(const COwnerPeer& owner, const bool committed) noexcept
    {
        return owner.m_devices.m_phase == (committed ? CDeviceOwner::EPhase::rechecking : CDeviceOwner::EPhase::preflight_query);
    }
};

struct SBaselineTestAccess
{
    static void session_fixture(CPrepPeer& prep, const std::uint64_t resource) noexcept
    {
        prep.m_qualification.m_test = CPrepQualification::ETest::session_run;
        prep.m_qualification.m_session_resource = resource;
        prep.m_qualification.m_test_client = { 72u };
        prep.m_qualification.m_test_slot = 17;
        prep.m_qualification.m_test_ok = true;
    }
    static void transition_fixture(CPrepPeer& prep, const std::uint64_t resource) noexcept
    {
        session_fixture(prep, resource);
        prep.m_qualification.m_transition_requested = true;
    }
    static bool transition_refused(const CPrepPeer& prep) noexcept
    {
        const CPrepQualification& fixture = prep.m_qualification;
        return !fixture.m_test_ok && !fixture.m_transition_requested && fixture.m_session_stopped;
    }
    static void compute_fixture(CPrepPeer& prep, const std::uint64_t resource) noexcept
    {
        prep.m_qualification.m_test = CPrepQualification::ETest::compute_run;
        prep.m_qualification.m_compute_resource = resource;
        prep.m_qualification.m_test_client = { 72u };
        prep.m_qualification.m_test_slot = 17;
        prep.m_qualification.m_test_ok = true;
    }
    static void discard_session_fixture(CPrepPeer& prep) noexcept
    {
        prep.m_qualification.m_test = CPrepQualification::ETest::idle;
        prep.m_qualification.m_test_client = {};
    }
    static bool limit_comparison(CBaseline& baseline) noexcept
    {
        if (baseline.m_phase != CBaseline::EPhase::compare)
        {
            return false;
        }
        baseline.m_comparison.clear();
        schema::SDataOperationLimits limits;
        limits.result_bytes = 1u;
        return baseline.m_comparison.begin(baseline.m_adopted, *baseline.m_candidate, limits);
    }
    static unsigned phase(const CBaseline& baseline) noexcept { return static_cast<unsigned>(baseline.m_phase); }
    using AuditPhase = CAuditCapture::EPhase;
    static unsigned phase(const AuditPhase value) noexcept { return 100u + static_cast<unsigned>(value); }
    static unsigned phase(const CAuditCapture& capture) noexcept { return phase(capture.m_phase); }
    static const SAuditProvenance& provenance(const CAuditCapture& capture) noexcept { return capture.m_result.provenance; }
    static CByteConstView current(const CAuditCapture& capture) noexcept { return capture.m_current.buffer_bytes(); }
    static CByteConstView combined(const CAuditCapture& capture) noexcept { return capture.m_combined.file_bytes(); }
    static bool inputs_retired(const CAuditCapture& capture) noexcept
    {
        return detached(capture) && !capture.m_platform_view.is_ready() && !capture.m_platform_block.loaded_ready() &&
            !capture.m_snapshot.is_ready();
    }
    static bool traversing(const CAuditCapture& capture) noexcept
    {
        return (capture.m_phase == CAuditCapture::EPhase::traverse_source) && capture.m_view.is_ready() &&
            capture.m_source.descriptor && (capture.m_view.file_bytes().data() == capture.m_source.descriptor->bytes.data());
    }
    static bool detached(const CAuditCapture& capture) noexcept
    {
        return !capture.m_view.is_ready() && !capture.m_block.file_bytes().size() && !capture.m_source.descriptor;
    }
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
    static std::uint64_t instance(const CAuditCapture& capture) noexcept { return capture.m_current_instance; }
};
}

namespace audit_tests
{
using namespace rendering::vulkan;
using namespace platform_report_v1;
SAccess controlled_access() noexcept;
SAccess controlled_setup() noexcept;
void controlled_compute_atom(const std::uint64_t atom) noexcept;
void controlled_compute_noncoherent() noexcept;
void controlled_driver_version(const std::uint32_t version) noexcept;
void controlled_pipeline_requirement(const unsigned requirement) noexcept;
void controlled_session_capability(const unsigned variant) noexcept;
void controlled_competitors() noexcept;

static bool source_report(CBakedDocumentBlock& result, const std::uint64_t capture, const bool captured = false) noexcept
{
    platform::runtime::SReportCandidate candidate;
    PlatformReportHeader& h = candidate.header;
    h.kind = PlatformReportKind::platform_report;
    h.schema_version = 1u;
    h.monitors = { -1, 0, 0u };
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

//==============================================================================
//  Audit and device ownership fixtures
//==============================================================================

struct SAuditPrepDomain : rendering::SRenderingWork
{
    using SRenderingWork::SRenderingWork;
    static constexpr thread_ids::id_type k_thread = thread_ids::render_prep;
};

class CDeviceTestOwner : public COwnerPeer
{
public:
    explicit CDeviceTestOwner(const modules::SExecutionContext& context) noexcept
        : COwnerPeer{ functions(), *context.communication } {}
private:
    static const SLoader& functions() noexcept
    {
        static const SLoader value = vulkan_tests::loader(native_loader().backend);
        return value;
    }
};

using TDeviceWorker = rendering::TRenderWorker<rendering::SRenderingWork, CDeviceTestOwner>;

// The gap before elapsed_ns belongs to the payload and survives repacking.
static constexpr std::size_t k_padding = offsetof(PlatformQueryResult, call_count) + sizeof(PlatformQueryResult::call_count);
static_assert(k_padding < offsetof(PlatformQueryResult, elapsed_ns));

static bool query_bytes(const schema::CDataBlockView& view, CByteConstView& bytes)
{
    schema::CDataValueView row;
    return view.value(view.find_collection(CStringView{ "PlatformQueryResult" }, CStringView{ "queries" }), 0u, row) &&
        view.bytes(row, bytes) && (bytes.size() == sizeof(PlatformQueryResult));
}

struct SProbe
{
    tests::TTestContext& test;
    std::vector<threading::CErasedPodMsg> pods, replies;
    threading::CErasedOwnerMsg owner;
    modules::CCommunication communication{ functions, this };
    threading::SBatchShared batch_shared;
    threading::CThreadControlState batch_control;
    std::atomic<std::uint32_t> batch_pending{};
    threading::CBatchClient batch{ batch_shared, batch_control, batch_pending, module_ids::rendering, this };
    rendering::SWorkerConfiguration configuration{ { 8u }, thread_ids::render_prep };
    modules::SExecutionContext context{ setup() };
    rendering::CRenderPrep pipeline_domain{ context };
    rendering::TRenderWorker<SAuditPrepDomain, CPrepPeer> worker{ context };
    CPrepPeer& prep{ worker.peer_work() };
    rendering::CPlatformDependency dependency, report_dependency;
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
    bool corrupt_bytes{}, check_composition{}, alter_padding{};
    SBaselineTestAccess::AuditPhase fail_phase{};
    memory::CMemoryContext* failure_context{};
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
    bool compute_worker_budget{};
    unsigned worker_markers{}, worker_retirements{};
    modules::SExecutionProgress worker_progress;
    COwnerPeer* device_owner{};
    TDeviceWorker* device_worker{};
    modules::SExecutionProgress owner_progress;
    unsigned owner_markers{}, owner_retirements{};
    modules::CCommunication owner_communication{ owner_functions, this };
    bool owner_busy{}, owner_wake_failed{}, expect_owner_failure{}, owner_failure_observed{};
    bool device_result_busy{}, device_return_busy{}, device_grant_busy{};
    unsigned device_return_attempts{}, device_return_posts{};
    bool device_terminal_return_busy{};
    unsigned device_terminal_return_attempts{}, device_terminal_return_posts{};
    const SDeviceWindowBridge* window_bridge{};
    bool pipeline_mode{};
    bool pipeline_hold_batch{};
    bool pipeline_coexist{};
    unsigned pipeline_mutation{};
    SPipelineDescriptor pipeline_altered;
    int pipeline_wake_kind{ -1 };
    bool pipeline_wake_triggered{}, expect_prep_failure{}, prep_failure_observed{};
    unsigned pipeline_routes{};
    std::vector<threading::CErasedPodMsg> pipeline_assets;
    bool pipeline_hold_native{};
    threading::SBatchWork pipeline_held_work;
    threading::EBatchCompletion pipeline_completion{ threading::EBatchCompletion::executed };
    unsigned pipeline_pressure[5]{}, pipeline_posts[5]{};
    unsigned session_pressure[7]{}, session_posts[7]{};
    unsigned compute_pressure[4]{}, compute_posts[4]{};
    int compute_wake_kind{ -1 };
    bool compute_wake_triggered{};
    SComputeMessage compute_result_message;
    SComputeExecutionResult compute_result_copy;
    std::int32_t compute_result_slot{ -1 };
    int session_wake_kind{ -1 };
    bool session_mode{};
    unsigned fixture_reply_busy{}, fixture_reply_attempts{}, fixture_reply_posts{};

    static unsigned session_kind(const threading::CErasedPodMsg& pod) noexcept
    {
        SSessionMessage session;
        if (pod.copy_payload_to(session))
        {
            return static_cast<unsigned>(session.kind);
        }
        return 7u;
    }

    static modules::ESubmission MV_STD_ABI_CALL owner_post(void* const cookie, const modules::SDestination& destination,
        const threading::CErasedPodMsg& message) noexcept
    {
        SProbe& self = *static_cast<SProbe*>(cookie);
        const unsigned session_kind = self.session_kind(message);
        if ((session_kind < 7u) && self.session_pressure[session_kind])
        {
            --self.session_pressure[session_kind];
            return modules::ESubmission::busy;
        }
        if (self.window_bridge && (destination.kind == modules::SDestination::EKind::host))
        {
            return self.window_bridge->communication.submit(destination, message);
        }
        if (destination.token.value != 71u)
        {
            return modules::ESubmission::invalid;
        }
        SDeviceMessage device;
        SPipelineMessage pipeline;
        SComputeMessage compute;
        if (message.copy_payload_to(pipeline))
        {
            const unsigned kind = static_cast<unsigned>(pipeline.kind);
            if (self.pipeline_pressure[kind])
            {
                --self.pipeline_pressure[kind];
                return modules::ESubmission::busy;
            }
            ++self.pipeline_posts[kind];
            if (self.pipeline_wake_kind == static_cast<int>(kind))
            {
                self.pipeline_wake_kind = -1;
                self.pipeline_wake_triggered = self.expect_owner_failure = true;
                self.replies.push_back(message);
                return modules::ESubmission::published_wake_failed;
            }
        }
        if (message.copy_payload_to(compute))
        {
            const unsigned kind = static_cast<unsigned>(compute.kind);
            if (self.compute_pressure[kind])
            {
                --self.compute_pressure[kind];
                return modules::ESubmission::busy;
            }
            ++self.compute_posts[kind];
            if ((compute.kind == EComputeMessage::result) && compute.descriptor &&
                (compute.descriptor_size == sizeof(SComputeExecutionResult)))
            {
                self.compute_result_message = compute;
                self.compute_result_copy = *static_cast<const SComputeExecutionResult*>(compute.descriptor);
                self.compute_result_slot = message.query_async_slot();
            }
        }
        if (self.owner_busy || (self.device_result_busy && message.copy_payload_to(device) && (device.kind == EDeviceMessage::result)))
        {
            return modules::ESubmission::busy;
        }
        if (self.device_grant_busy && message.copy_payload_to(device) && (device.kind == EDeviceMessage::grant))
        {
            return modules::ESubmission::busy;
        }
        self.replies.push_back(message);
        if (session_kind < 7u) ++self.session_posts[session_kind];
        if (message.copy_payload_to(compute) &&
            (self.compute_wake_kind == static_cast<int>(compute.kind)))
        {
            self.compute_wake_kind = -1;
            self.compute_wake_triggered = self.expect_owner_failure = true;
            return modules::ESubmission::published_wake_failed;
        }
        if (static_cast<int>(session_kind) == self.session_wake_kind)
        {
            self.session_wake_kind = -1;
            self.expect_owner_failure = true;
            return modules::ESubmission::published_wake_failed;
        }
        return self.owner_wake_failed ? modules::ESubmission::published_wake_failed : modules::ESubmission::accepted;
    }
    static modules::ESubmission MV_STD_ABI_CALL owner_intent(void* const cookie, const modules::SExecutionIntent& value) noexcept
    {
        SProbe& self = *static_cast<SProbe*>(cookie);
        if (value.kind == modules::SExecutionIntent::EKind::connection_quiescent) ++self.owner_retirements;
        return modules::ESubmission::accepted;
    }
    static modules::ESubmission MV_STD_ABI_CALL owner_post_owner(void* const cookie,
        const modules::SDestination& destination, threading::CErasedOwnerMsg&& message) noexcept
    {
        SProbe& self = *static_cast<SProbe*>(cookie);
        if (self.window_bridge && message.is_message_a<modules::AcquireModuleDependencyRequest>())
        {
            return self.window_bridge->communication.submit(destination, std::move(message));
        }
        return modules::ESubmission::invalid;
    }
    static inline const modules::SCommunicationV1 owner_functions{ &owner_post, &owner_post_owner, &owner_intent };

    modules::SExecutionNotification owner_link() const noexcept
    {
        modules::SExecutionNotification value = worker_link();
        value.first = { 10u };
        value.peer = system_ids::ops::make_system_id(module_ids::rendering, thread_ids::render_prep);
        return value;
    }
    void owner_event(const modules::EExecutionEvent event, const modules::SExecutionNotification notice = {},
        const threading::CErasedPodMsg* const message = nullptr, const std::uint64_t budget = 2000000u)
    {
        modules::SInvocation invocation;
        invocation.time_budget_ns = budget;
        invocation.event = event;
        invocation.notification = notice;
        invocation.message = message;
        const modules::SExecutionNotification link = owner_link();
        invocation.source = { connections::SSource::EKind::direct, link.peer, link.first, link.connection };
        const unsigned calls = session_mode ? session_tests::calls() : 0u;
        const modules::EExecutionStatus status = device_worker->dispatch(invocation, owner_progress);
        if (status == modules::EExecutionStatus::failed)
        {
            TEST_EXPECT(test, expect_owner_failure);
            owner_failure_observed = true;
            expect_owner_failure = false;
        }
        else TEST_EXPECT(test, status == modules::EExecutionStatus::success);
        if (session_mode)
        {
            TEST_EXPECT(test, ((session_tests::calls() - calls) <= 7u));
        }
    }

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
        if (compute_worker_budget) invocation.time_budget_ns = 2000000u;
        invocation.event = event;
        invocation.notification = notice;
        const modules::EExecutionStatus status = worker.dispatch(invocation, worker_progress);
        if (status == modules::EExecutionStatus::failed)
        {
            TEST_EXPECT(test, expect_prep_failure);
            prep_failure_observed = true;
            expect_prep_failure = false;
        }
        else TEST_EXPECT(test, status == modules::EExecutionStatus::success);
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
        value.batch = &batch;
        value.creation_context = &configuration;
        value.address = system_ids::ops::make_system_id(module_ids::rendering, thread_ids::render_prep);
        return value;
    }
    static modules::ESubmission MV_STD_ABI_CALL post(void* const cookie, const modules::SDestination& destination,
        const threading::CErasedPodMsg& pod) noexcept
    {
        SProbe& self = *static_cast<SProbe*>(cookie);
        modules::RunTestsResult fixture;
        if (pod.copy_payload_to(fixture))
        {
            TEST_EXPECT(self.test, ((destination.token.value == 72u) && (pod.query_async_slot() == 17) &&
                (fixture.status == modules::ETestRunStatus::failed) && !fixture.passed && (fixture.failed == 1u)));
            ++self.fixture_reply_attempts;
            if (self.fixture_reply_busy)
            {
                --self.fixture_reply_busy;
                return modules::ESubmission::busy;
            }
            ++self.fixture_reply_posts;
            return modules::ESubmission::accepted;
        }
        const unsigned session_kind = self.session_kind(pod);
        if ((session_kind < 7u) && self.session_pressure[session_kind])
        {
            --self.session_pressure[session_kind];
            return modules::ESubmission::busy;
        }
        if (self.pipeline_coexist && (pod.query_async_slot() >= rendering::CResourceRequests::k_first_slot) &&
            (pod.query_async_slot() < (rendering::CResourceRequests::k_first_slot + 2)) &&
            (pod.is_payload_a<AssetAcquireRequest>() || pod.is_payload_a<AssetReleaseRequest>()))
        {
            self.pipeline_assets.push_back(pod);
            return modules::ESubmission::accepted;
        }
        SDeviceMessage device;
        SPipelineMessage pipeline;
        SComputeMessage compute;
        if (pod.copy_payload_to(pipeline))
        {
            const unsigned kind = static_cast<unsigned>(pipeline.kind);
            if (self.pipeline_pressure[kind])
            {
                --self.pipeline_pressure[kind];
                return modules::ESubmission::busy;
            }
            ++self.pipeline_posts[kind];
            if (self.pipeline_mutation && (pipeline.kind == EPipelineMessage::offer))
            {
                self.pipeline_altered = *pipeline.descriptor;
                SPipelineDescriptor& changed = self.pipeline_altered;
                switch (self.pipeline_mutation)
                {
                    case 1u:
                    {
                        ++changed.link.token.value;
                        break;
                    }
                    case 2u:
                    {
                        ++changed.link.local.value;
                        break;
                    }
                    case 3u:
                    {
                        ++changed.device;
                        break;
                    }
                    case 4u:
                    {
                        changed.recipe.colour = VK_FORMAT_D32_SFLOAT;
                        break;
                    }
                    case 5u:
                    {
                        changed.correlation = 0u;
                        break;
                    }
                    case 6u:
                    {
                        changed.source_hash = 0u;
                        break;
                    }
                    case 7u:
                    {
                        ++changed.selected.capture;
                        break;
                    }
                    case 8u:
                    {
                        changed.selected.uuid[0] ^= 1u;
                        break;
                    }
                    case 9u:
                    {
                        ++changed.device_grant;
                        break;
                    }
                    case 10u:
                    {
                        changed.correlation = 0u;
                        break;
                    }
                    case 11u:
                    {
                        changed.selected.local = 0u;
                        break;
                    }
                    case 12u:
                    {
                        changed.presentation = 1u;
                        break;
                    }
                }
                pipeline.descriptor = &changed;
                if ((self.pipeline_mutation == 13u) || (self.pipeline_mutation == 14u))
                {
                    alignas(SPipelineDescriptor) static const std::uint32_t short_size[]{ 8u, 1u };
                    alignas(SPipelineDescriptor) static const std::uint32_t wrong_version[]{ sizeof(SPipelineDescriptor), 2u };
                    pipeline.descriptor = reinterpret_cast<const SPipelineDescriptor*>(
                        (self.pipeline_mutation == 13u) ? short_size : wrong_version);
                }
                self.pods.push_back(threading::make_pod_message(pod.query_async_slot(), pipeline));
                return modules::ESubmission::accepted;
            }
            if (self.pipeline_wake_kind == static_cast<int>(kind))
            {
                self.pipeline_wake_kind = -1;
                self.pipeline_wake_triggered = self.expect_prep_failure = true;
                self.pods.push_back(pod);
                return modules::ESubmission::published_wake_failed;
            }
        }
        if (pod.copy_payload_to(compute))
        {
            const unsigned kind = static_cast<unsigned>(compute.kind);
            if (self.compute_pressure[kind])
            {
                --self.compute_pressure[kind];
                return modules::ESubmission::busy;
            }
            ++self.compute_posts[kind];
        }
        const bool terminal_return = pod.copy_payload_to(device) && (device.kind == EDeviceMessage::result_returned);
        if (terminal_return) ++self.device_terminal_return_attempts;
        if (self.device_terminal_return_busy && terminal_return)
        {
            return modules::ESubmission::busy;
        }
        if (terminal_return) ++self.device_terminal_return_posts;
        const bool device_return = pod.copy_payload_to(device) && (device.kind == EDeviceMessage::returned);
        if (device_return) ++self.device_return_attempts;
        if (self.device_return_busy && device_return)
        {
            return modules::ESubmission::busy;
        }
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
        if (device_return) ++self.device_return_posts;
        self.pods.push_back(pod);
        if (session_kind < 7u) ++self.session_posts[session_kind];
        if (pod.copy_payload_to(compute) &&
            (self.compute_wake_kind == static_cast<int>(compute.kind)))
        {
            self.compute_wake_kind = -1;
            self.compute_wake_triggered = self.expect_prep_failure = true;
            return modules::ESubmission::published_wake_failed;
        }
        if (static_cast<int>(session_kind) == self.session_wake_kind)
        {
            self.session_wake_kind = -1;
            self.expect_prep_failure = true;
            return modules::ESubmission::published_wake_failed;
        }
        return modules::ESubmission::accepted;
    }
    static modules::ESubmission MV_STD_ABI_CALL post_owner(void* const cookie, const modules::SDestination& destination,
        threading::CErasedOwnerMsg&& message) noexcept
    {
        SProbe& self = *static_cast<SProbe*>(cookie);
        if (self.window_bridge && !self.baseline_fixture && !self.device_worker && message.is_message_a<modules::AcquireModuleDependencyRequest>())
        {
            return self.window_bridge->communication.submit(destination, std::move(message));
        }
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
        if (check_composition)
        {
            platform::runtime::SReportCandidate candidate;
            TEST_EXPECT(test, (baseline_platform(candidate) && tests::compose_report(candidate, source)));
        }
        else if (partial_platform)
        {
            platform::runtime::SReportCandidate candidate;
            const unsigned subsidiary = (partial_platform == 1u) ? 0u : ((partial_platform <= 5u) ? (partial_platform - 1u) : 5u);
            TEST_EXPECT(test, baseline_platform(candidate, subsidiary));
            candidate.header.capture_id = source_capture;
            if (partial_platform == 1u)
            {
                candidate.sources[0].current_settings = {};
                candidate.sources[0].current_settings.applicable_fields =
                    candidate.sources[0].current_settings.expected_fields = platform::reports::windows::settings_fields;
                candidate.sources[0].current_settings.query_id = 11u;
                candidate.sources[0].current_settings.known_fields = PlatformDesktopFields::depth;
                candidate.sources[0].current_settings.bits_per_pixel = 32u;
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
        if (check_composition)
        {
            schema::CDataBlockView view;
            schema::SDataOperationDiagnostic binding;
            CByteConstView bytes;
            TEST_EXPECT(test, (view.bind(checked, {}, binding) && query_bytes(view, bytes)));
            if (bytes.data())
            {
                for (std::size_t index = k_padding; index < offsetof(PlatformQueryResult, elapsed_ns); ++index)
                {
                    TEST_EXPECT(test, (bytes.data()[index] == 0u));
                }
                if (alter_padding) const_cast<std::uint8_t*>(bytes.data())[k_padding] = 0xa5u;
            }
        }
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
        if (device_worker && (pod.is_payload_a<SMessage>() ||
            pod.is_payload_a<SDeviceMessage>() || pod.is_payload_a<SPipelineMessage>() ||
            pod.is_payload_a<SSessionMessage>() || pod.is_payload_a<SComputeMessage>() ||
            pod.is_payload_a<rendering::RequestsClosed>()))
        {
            if (pod.is_payload_a<rendering::RequestsClosed>()) ++worker_markers;
            owner_event(modules::EExecutionEvent::message, {}, &pod);
            return;
        }
        if (device_owner && (pod.is_payload_a<SMessage>() ||
            pod.is_payload_a<SDeviceMessage>() || pod.is_payload_a<SPipelineMessage>() ||
            pod.is_payload_a<SSessionMessage>() || pod.is_payload_a<SComputeMessage>()))
        {
            TEST_EXPECT(test, device_owner->receive(pod, false));
            return;
        }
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
                invocation.time_budget_ns = 2000000u;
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
                TEST_EXPECT(test, SBaselineTestAccess::detached(prep.audit()));
                released_source = true;
                std::memset(source.buffer_bytes().data(), 0xdd, source.buffer_bytes().size());
                source = {};
                snapshot = {};
            }
            else
            {
                TEST_EXPECT(test, (release.acquisition == CAssetAcquisitionId{ 102u }) && !released_output);
                TEST_EXPECT(test, SBaselineTestAccess::inputs_retired(prep.audit()));
                released_output = true;
                std::memset(output.buffer_bytes().data(), 0xdd, output.buffer_bytes().size());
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
            TEST_EXPECT(test, ((request->operation == schema::ESchemaAssembly::existing) && (request->input_count == 1u) &&
                (request->inputs.slots[0].kind == ESchemaInput::owned_document)));
            const schema::SSchemaProcessSource inputs[3]{ { &request->inputs.slots[0].document } };
            schema::SSchemaProcessingDiagnostic error;
            TEST_EXPECT(test, schema::process_schema(plan, inputs, request->limits, output, error));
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
            if (device_worker)
            {
                modules::SInvocation invocation;
                invocation.event = modules::EExecutionEvent::message;
                invocation.message = &message;
                if (message.is_payload_a<SMessage>() ||
                    message.is_payload_a<SDeviceMessage>() || message.is_payload_a<SPipelineMessage>() ||
                    message.is_payload_a<SSessionMessage>() || message.is_payload_a<SComputeMessage>() ||
                    message.is_payload_a<rendering::RequestsClosed>())
                {
                    const modules::SExecutionNotification link = worker_link();
                    invocation.source = { connections::SSource::EKind::direct, link.peer, link.first, link.connection };
                    if (message.is_payload_a<rendering::RequestsClosed>()) ++owner_markers;
                }
                const modules::EExecutionStatus status = worker.dispatch(invocation, worker_progress);
                if (status == modules::EExecutionStatus::failed)
                {
                    TEST_EXPECT(test, expect_prep_failure);
                    prep_failure_observed = true;
                    expect_prep_failure = false;
                }
                else TEST_EXPECT(test, status == modules::EExecutionStatus::success);
            }
            else if (worker_lifecycle && message.is_payload_a<rendering::RequestsClosed>())
            {
                const modules::SExecutionNotification link = worker_link();
                modules::SInvocation invocation;
                invocation.event = modules::EExecutionEvent::message;
                invocation.message = &message;
                invocation.source = { connections::SSource::EKind::direct, link.peer, link.first, link.connection };
                TEST_EXPECT(test, (worker.dispatch(invocation, worker_progress) == modules::EExecutionStatus::success));
            }
            else if (message.is_payload_a<SMessage>() ||
                message.is_payload_a<SDeviceMessage>() || message.is_payload_a<SPipelineMessage>() ||
                message.is_payload_a<SSessionMessage>() || message.is_payload_a<SComputeMessage>())
            {
                TEST_EXPECT(test, prep.receive(message, false));
            }
            else if (message.is_payload_a<modules::ModuleResult>()) TEST_EXPECT(test, report_dependency.consume(message) || dependency.consume(message));
            else TEST_EXPECT(test, prep.host(message, handled) && handled);
        }
        else if (!pods.empty())
        {
            const threading::CErasedPodMsg pod = pods.front();
            pods.erase(pods.begin());
            consume_pod(pod);
        }
        else if (owner.has_owner()) consume_owner();
        bool continuation{};
        if (pipeline_mode)
        {
            // Controlled delivery through the real batch queue and completion
            // client. CRenderPrep remains its only completion receiver.
            threading::SBatchWork work;
            bool acquired{};
            if (!pipeline_hold_batch)
            {
                threading::transports::TAcquiredArenaSlot<threading::SBatchWork, threading::k_batch_channel_capacity> item(batch_shared.work);
                if (item)
                {
                    work = *item;
                    acquired = item.recycle();
                }
            }
            if (acquired && pipeline_hold_native && (work.function == &CPipelineNativeJob::execute))
            {
                pipeline_held_work = work;
                acquired = false;
            }
            if (acquired)
            {
                pipeline_routes |= !work.correlation ? 1u : ((work.correlation & rendering::CShaderRequests::k_correlation_tag) ? 2u : 4u);
                if (pipeline_completion == threading::EBatchCompletion::executed) work.function(work.object);
                TEST_EXPECT(test, work.requester->complete({ work.correlation, pipeline_completion }));
                pipeline_completion = threading::EBatchCompletion::executed;
            }
            TEST_EXPECT(test, pipeline_domain.service(continuation));
        }
        if (device_worker)
        {
            worker_event(modules::EExecutionEvent::service_async);
            owner_event(modules::EExecutionEvent::service_async);
            if (window_bridge) window_bridge->step(window_bridge->context, *device_owner, SDevicePeerTestAccess::dependency(*device_owner));
            return;
        }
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
        if (device_owner) TEST_EXPECT(test, prep.service_local(continuation));
        else
        {
            const bool inject = failure_context &&
                (SBaselineTestAccess::phase(prep.audit()) == SBaselineTestAccess::phase(fail_phase));
            const tests::TMemoryContextScope scope{ inject ? failure_context : memory::get_ambient_memory_context() };
            TEST_EXPECT(test, prep.audit().progress(prep, &dependency, continuation));
            TEST_EXPECT(test, prep.baseline().progress(continuation));
        }
        const bool serviced_prep = prep.service(communication, { 71u }, false, (window_bridge && baseline_fixture) ? report_dependency : dependency);
        TEST_EXPECT(test, serviced_prep || expect_prep_failure);
        if (!serviced_prep)
        {
            prep_failure_observed = true;
            expect_prep_failure = false;
        }
        if (device_owner)
        {
            TEST_EXPECT(test, device_owner->service_local(continuation));
            const bool serviced = device_owner->service(owner_communication, { 71u }, false, dependency);
            TEST_EXPECT(test, (serviced || expect_owner_failure));
            if (!serviced)
            {
                owner_failure_observed = true;
                expect_owner_failure = false;
            }
        }
        if (window_bridge && baseline_fixture) TEST_EXPECT(test, report_dependency.progress(communication));
        TEST_EXPECT(test, dependency.progress(communication));
        if (window_bridge) window_bridge->step(window_bridge->context, *device_owner, dependency);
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
    using Phase = SBaselineTestAccess::AuditPhase;
    static constexpr Phase capture_boundaries[]{ Phase::acquiring, Phase::query_begin, Phase::query, Phase::reading,
        Phase::validate_source, Phase::traverse_source, Phase::snapshot_source, Phase::releasing_source,
        Phase::bind_snapshot, Phase::author, Phase::schema, Phase::schema_wait, Phase::bind_output, Phase::compose,
        Phase::release_output, Phase::releasing_output, Phase::dispose, Phase::disposing, Phase::admit_combined, Phase::finish };
    const bool capture = group >= 8u;
    const bool preparation = capture ? (group >= 12u) : (group >= 4u);
    constexpr unsigned per_group = std::extent_v<decltype(capture_boundaries)> >> 2u;
    const unsigned count = capture ? per_group : 4u;
    const unsigned first = (group & 3u) * count;
    for (unsigned i = first; i < (first + count); ++i)
    {
        const unsigned boundary = capture ? SBaselineTestAccess::phase(capture_boundaries[i]) : (i + 1u);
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
    if (!group)
    {
        SProbe probe{ test };
        probe.release_busy = 2u;
        TEST_EXPECT(test, (probe.prep.audit().capture({ 1u }) == EAuditOutcome::success));
        for (unsigned step = 0u; (step < 400u) && !SBaselineTestAccess::traversing(probe.prep.audit()); ++step)
        {
            probe.turn();
        }
        probe.turn();
        TEST_EXPECT(test, (SBaselineTestAccess::traversing(probe.prep.audit()) && !probe.released_source));
        TEST_EXPECT(test, (probe.prep.audit().cancel(1u) == EAuditOutcome::success));
        SAuditResult cancelled;
        TEST_EXPECT(test, (probe.finish(cancelled) && (cancelled.outcome == EAuditOutcome::cancelled) &&
            cancelled.cleanup_complete && !cancelled.published && probe.released_source && !probe.release_busy &&
            !probe.source.is_ready() && !probe.schema_requests));
    }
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
        if (!scenario)
        {
            const rendering::SWorkerLink link{ { 71u }, { 10u }, { 9u } };
            const std::uint64_t instance = SBaselineTestAccess::instance(probe.prep.audit());
            const SSelectionView* selected{};
            TEST_EXPECT(test, (probe.prep.audit().pin_selection(link, instance, result.provenance.owner,
                result.generation, selected) == EDeviceOutcome::success));
            TEST_EXPECT(test, (selected && selected->facts->complete && selected->devices && (selected->count == 1u)));
            const SSelectionView* refused{};
            TEST_EXPECT(test, (probe.prep.audit().pin_selection(link, instance, 0u, 0u, refused) == EDeviceOutcome::busy));
            TEST_EXPECT(test, (probe.prep.audit().capture({ 2u }) == EAuditOutcome::busy));
            probe.prep.return_access();
            TEST_EXPECT(test, (selected && selected->facts->complete && selected->devices && (selected->instance == instance)));
            TEST_EXPECT(test, !probe.prep.audit().return_selection({ { 72u }, { 10u }, { 9u } }, result.generation, instance));
            TEST_EXPECT(test, !probe.prep.audit().return_selection(link, (result.generation + 1u), instance));
            TEST_EXPECT(test, probe.prep.audit().return_selection(link, result.generation, instance));
            TEST_EXPECT(test, !probe.prep.audit().selection_pinned());
            TEST_EXPECT(test, (probe.prep.audit().pin_selection(link, instance, 0u, 0u, refused) == EDeviceOutcome::stale));
        }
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

void composition_cases(tests::TTestContext& test)
{
    using Phase = SBaselineTestAccess::AuditPhase;
    struct SFault
    {
        Phase phase;
        EAuditStage stage;
        bool fallback;
    };
    constexpr SFault faults[]{
        { Phase::snapshot_source, EAuditStage::snapshot, true },
        { Phase::bind_snapshot, EAuditStage::rebind, true },
        { Phase::bind_output, EAuditStage::host_block, false },
        { Phase::compose, EAuditStage::compose, false },
        { Phase::admit_combined, EAuditStage::admission, false },
        { Phase::finish, EAuditStage::publication, false }
    };
    tests::TAllocationFailureFixture requests;
    memory::CMemoryAllocator allocator{ &requests, &tests::allocate_with_failure, &tests::deallocate_test_memory };
    memory::CMemoryContext context{ allocator };
    SProbe probe{ test };
    probe.check_composition = probe.pressure = true;
    CAuditCapture& audit = probe.prep.audit();
    std::uint64_t correlation{};
    for (const SFault fault : faults)
    {
        // Allow the association vector before rejecting snapshot allocation.
        requests = {};
        requests.fail_on = (fault.phase == Phase::snapshot_source) ? 1u : 0u;
        probe.failure_context = &context;
        probe.fail_phase = fault.phase;
        probe.release_busy = probe.disposal_busy = 2u;
        const CByteConstView prior = SBaselineTestAccess::current(audit);
        TEST_EXPECT(test, (audit.capture({ ++correlation }) == EAuditOutcome::success));
        SAuditResult result;
        TEST_EXPECT(test, (probe.finish(result) && requests.failed && result.cleanup_complete &&
            (result.schema_status == ESchemaProcessStatus::success) && (result.provenance.capture == correlation) &&
            probe.released_source && probe.released_output && probe.disposed && SBaselineTestAccess::inputs_retired(audit)));
        const SAuditFailure& failure = fault.fallback ? result.platform_failure : result.local_failure;
        TEST_EXPECT(test, ((failure.stage == fault.stage) && (failure.diagnostic.reason == schema::EDataOperationReason::allocation_failed)));
        if (fault.fallback)
        {
            TEST_EXPECT(test, (result.published &&
                (result.local_failure.stage == EAuditStage::none) && (result.provenance.platform_status == EQueryStatus::failed) &&
                !result.provenance.platform.platform_instance.value && !result.provenance.platform.capture_id && !result.provenance.revision));
            CBaselineReport checked;
            schema::SDataOperationDiagnostic diagnostic;
            const schema::CDataBlockView& view = checked.view();
            schema::CDataValueView row;
            rendering_audit_v1::VulkanAuditAssociation association{};
            TEST_EXPECT(test, ((checked.open(result.report.buffer_bytes().const_view(), diagnostic) == EBaselineValidation::valid) &&
                !view.find_instance(CStringView{ "PlatformReportHeader" }, CStringView{ "report" }) &&
                view.value(view.find_collection(CStringView{ k_association_type }, CStringView{ "vulkan_associations" }), 0u, row) &&
                checked.readers().associations.read(view, row, association) &&
                (association.match == static_cast<unsigned>(EAssociation::unavailable)) && !association.platform_adapter));
        }
        else
        {
            TEST_EXPECT(test, ((result.outcome == EAuditOutcome::failed) && !result.published && result.retained_current &&
                (SBaselineTestAccess::current(audit).data() == prior.data()) && audit.live({ 2u, 1u })));
            TEST_EXPECT(test, (result.report.is_ready() == (fault.stage == EAuditStage::publication)));
        }
        TEST_EXPECT(test, context.is_attribution_empty());
    }
}

void mode_cases(tests::TTestContext& test)
{
    using Phase = SBaselineTestAccess::AuditPhase;
    CBaselineReport saved[2];
    for (unsigned attempt = 0u; attempt < 2u; ++attempt)
    {
        SProbe probe{ test };
        probe.check_composition = probe.pressure = true;
        probe.alter_padding = attempt != 0u;
        probe.release_busy = probe.disposal_busy = 2u;
        CAuditCapture& audit = probe.prep.audit();
        TEST_EXPECT(test, (audit.capture({ 1u }) == EAuditOutcome::success));
        const void* destination{};
        SAuditResult result;
        for (unsigned step = 0u; step < 400u; ++step)
        {
            probe.turn();
            if (SBaselineTestAccess::phase(audit) == SBaselineTestAccess::phase(Phase::compose))
            {
                TEST_EXPECT(test, (probe.released_source && probe.close_settled && !probe.released_output));
                schema::CBakedDataBlock fragment;
                schema::SDataBlockDiagnostic storage;
                schema::SDataOperationDiagnostic diagnostic;
                schema::CDataBlockView view;
                TEST_EXPECT(test, (fragment.attach_borrowed(probe.output.buffer_bytes().const_view(), storage) &&
                    view.bind(fragment, {}, diagnostic) && !view.find_instance(CStringView{ "PlatformReportHeader" }, CStringView{ "report" }) &&
                    !validate_audit(view, SBaselineTestAccess::provenance(audit))));
            }
            if (SBaselineTestAccess::phase(audit) == SBaselineTestAccess::phase(Phase::finish))
            {
                TEST_EXPECT(test, (probe.released_output && probe.disposed && SBaselineTestAccess::inputs_retired(audit)));
                destination = SBaselineTestAccess::combined(audit).data();
            }
            if (audit.take_result(result)) break;
        }
        TEST_EXPECT(test, (result.published && result.cleanup_complete && (probe.schema_requests == 1u) && destination &&
            (destination == result.report.buffer_bytes().data()) && !SBaselineTestAccess::combined(audit).size()));
        if (!result.published || !destination)
        {
            return;
        }
        const CByteConstView current = SBaselineTestAccess::current(audit);
        TEST_EXPECT(test, ((current.data() != destination) && (current.size() == result.report.buffer_bytes().size()) &&
            !std::memcmp(current.data(), destination, current.size())));
        std::memset(result.report.buffer_bytes().data(), 0xdd, result.report.buffer_bytes().size());
        result.report = {};
        const std::string path = test_environment::test_output_path(attempt ? "padding-altered.bsd" : "padding-authored.bsd");
        TEST_EXPECT(test, platform::filesystem::saveFile(path.c_str(), current));
        CByteBuffer disk = platform::filesystem::loadFile(path.c_str(), 0u, 128u);
        schema::SDataOperationDiagnostic diagnostic;
        CBaselineReport& report = saved[attempt];
        TEST_EXPECT(test, (report.open(disk.const_view(), diagnostic) == EBaselineValidation::valid));
        disk = {};
        const schema::CDataBlockView& view = report.view();
        CByteConstView bytes;
        TEST_EXPECT(test, (query_bytes(view, bytes) && (bytes.data()[k_padding] == (attempt ? 0xa5u : 0u))));
        TEST_EXPECT(test, (validate_audit(view, result.provenance) && inspect_audit(view).report.succeeded()));
        platform::runtime::SReportCandidate expected;
        TEST_EXPECT(test, baseline_platform(expected));
        const schema::CDataEntryHandle modes = view.find_collection(CStringView{ "PlatformDisplayModeValue" }, CStringView{ "mode_values" });
        for (std::uint32_t i = 0u; i < 2u; ++i)
        {
            schema::CDataValueView row;
            PlatformDisplayModeValue observed{};
            TEST_EXPECT(test, (view.value(modes, i, row) && report.readers().modes.read(view, row, observed) &&
                !platform::reports::compare_modes(observed, expected.modes[i])));
        }
    }
    CBaselineComparison comparison;
    SBaselineComparison result;
    TEST_EXPECT(test, comparison.begin(&saved[0], saved[1]));
    for (unsigned step = 0u; !comparison.finished() && (step < 100000u); ++step)
    {
        (void)comparison.advance();
    }
    TEST_EXPECT(test, (comparison.take_result(result) && result.complete && !result.has_changes && !result.has_unresolved));
}

static void standalone_cases(tests::TTestContext& test, const schema::CResolvedTypes& canonical)
{
    using namespace platform::reports;
    for (const bool malformed : { false, true })
    {
        platform::runtime::SReportCandidate native;
        TEST_EXPECT(test, baseline_platform(native));
        if (malformed) native.modes[1].scan.native_code = 2u;
        CBakedDocumentBlock encoded;
        schema::CBakedDataBlock block;
        schema::SDataBlockDiagnostic storage;
        schema::SDataOperationDiagnostic diagnostic;
        TEST_EXPECT(test, (tests::compose_report(native, encoded) && block.adopt_local(std::move(encoded), storage)));
        const SCaptureIdentity capture{ { native.header.platform_instance }, native.header.capture_id };
        tests::TAllocationFailureFixture requests;
        memory::CMemoryAllocator allocator{ &requests, &tests::allocate_with_failure, &tests::deallocate_test_memory };
        memory::CMemoryContext context{ allocator };
        tests::TMemoryContextScope scope{ &context };
        schema::CDataBlockView view;
        TEST_EXPECT(test, view.bind(block, {}, diagnostic));
        const tests::TAllocationFailureFixture binding = requests;
        CReportValidation validation;
        const auto validate = [&](const bool borrowed)
        {
            requests = {};
            SFailure failure = borrowed ? validation.begin(view, capture, canonical) : validation.begin(block, capture, {}, canonical);
            TEST_EXPECT(test, (failure.reason == EReason::none));
            bool complete{};
            while (!complete && (failure.reason == EReason::none)) failure = validation.advance(complete);
            TEST_EXPECT(test, ((complete != malformed) && (failure.reason == (malformed ? EReason::invalid_data : EReason::none))));
            validation.clear();
            return requests;
        };
        const tests::TAllocationFailureFixture owned = validate(false);
        const tests::TAllocationFailureFixture borrowed = validate(true);
        TEST_EXPECT(test, (owned.attempts == (binding.attempts + borrowed.attempts)));
        TEST_EXPECT(test, (owned.bytes == (binding.bytes + borrowed.bytes)));
        std::printf("Platform %zu bytes malformed %u allocations/bytes bind %zu/%zu owned %zu/%zu borrowed %zu/%zu\n",
            view.file_bytes().size(), static_cast<unsigned>(malformed), binding.attempts, binding.bytes,
            owned.attempts, owned.bytes, borrowed.attempts, borrowed.bytes);
        requests.reject_all = true;
        TEST_EXPECT(test, (validation.begin(view, capture, canonical).reason == EReason::allocation_failed));
        TEST_EXPECT(test, (requests.failed && view.is_ready()));
    }
}

void section_cases(tests::TTestContext& test)
{
    CLiveDocument declarations;
    schema::CResolvedTypes canonical;
    schema::SDiagnostic error;
    TEST_EXPECT(test, (document_parser::parse(platform::reports::schema_source(), declarations).accepted() &&
        canonical.resolve(declarations, error)));
    standalone_cases(test, canonical);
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
    platform::reports::CReportValidation standalone;
    TEST_EXPECT(test, (standalone.begin(view, result.provenance.platform, canonical).reason == platform::reports::EReason::invalid_data));
    standalone.clear();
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

static SAccess device_audit_dispatch;
static PFN_vkGetInstanceProcAddr device_creation_dispatch{};
static PFN_vkGetInstanceProcAddr device_surface_dispatch{};

static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL device_supplement(const VkInstance instance, const char* const name)
{
    if (device_surface_dispatch)
    {
        const PFN_vkVoidFunction surface = device_surface_dispatch(instance, name);
        if (surface) return surface;
    }
    if (std::strcmp(name, "vkEnumeratePhysicalDevices") == 0)
    {
        return reinterpret_cast<PFN_vkVoidFunction>(device_audit_dispatch.enumerate);
    }
    const PFN_vkVoidFunction creation = device_creation_dispatch(instance, name);
    return creation ? creation : device_audit_dispatch.resolve(instance, name);
}

void terminal_device_setup(tests::TTestContext& test) noexcept
{
    device_audit_dispatch = controlled_setup();
    device_creation_dispatch = device_tests::controlled_dispatch(test);
    vulkan_tests::driver() = {};
    vulkan_tests::driver().supplementary = &device_supplement;
}

bool terminal_session_setup(COwnerPeer& owner, tests::TTestContext& test, const SDeviceAccess& access) noexcept
{
    return SSessionTestAccess::inject_retained_native(SDevicePeerTestAccess::session(owner), session_tests::retained_setup(test, access));
}
bool terminal_session_pending(COwnerPeer& owner) noexcept
{
    return SDevicePeerTestAccess::session(owner).native_pending() && !owner.pipelines().unresolved_children() && session_tests::live();
}
bool terminal_compute_setup(COwnerPeer& owner, tests::TTestContext& test, const SDeviceAccess& access) noexcept
{
    if (!SDevicePeerTestAccess::reserve(owner, EPipelineKind::compute_u32))
    {
        return false;
    }
    if (SComputeTestAccess::inject_retained_native(SDevicePeerTestAccess::compute(owner),
        compute_tests::retained_setup(test, access)))
    {
        return true;
    }
    SDevicePeerTestAccess::release(owner, EPipelineKind::compute_u32);
    return false;
}
bool terminal_compute_pending(COwnerPeer& owner) noexcept
{
    return SDevicePeerTestAccess::workload(owner, EPipelineKind::compute_u32) &&
        SDevicePeerTestAccess::compute(owner).native_pending() &&
        compute_tests::retained_live() && !device_tests::destroyed_devices();
}

static bool finish_device(SProbe& probe, SDeviceResult& result)
{
    for (unsigned turn = 0u; turn < 2000u; ++turn)
    {
        probe.turn();
        if (probe.prep.devices().take_result(result))
        {
            std::cout << "device result outcome " << static_cast<unsigned>(result.failure.outcome) << " generation " << result.generation
                << " previous " << result.previous << " old retired " << result.old_retired << '\n';
            return true;
        }
    }
    return false;
}

static bool copy_device_access(void* const cookie, const SDeviceAccess& access) noexcept
{
    std::memcpy(cookie, &access, sizeof(access));
    return true;
}

static void device_window_reuse(SProbe& probe, COwnerPeer& owner, const SDeviceWindowBridge& bridge,
    const unsigned scenario, const SMessage& instance, SDeviceResult& result)
{
    tests::TTestContext& test = probe.test;
    const CWindowSession& window = SDevicePeerTestAccess::window(owner);
    const bool native_loss = (scenario == 11u) || (scenario == 12u) || (scenario == 14u) || (scenario == 16u);
    const bool failed = (scenario == 13u) || (scenario == 14u);
    const bool cancelled = (scenario == 15u) || (scenario == 16u);
    const bool pending_close = scenario == 17u, incoming_close = scenario == 18u;
    const bool output_pressure = scenario == 19u, replacement = scenario == 20u;
    const std::uint64_t grant = SDevicePeerTestAccess::grant(owner);
    SDeviceAccess original;
    TEST_EXPECT(test, probe.prep.devices().query(&copy_device_access, &original));
    bridge.change(bridge.context, 4u);
    for (unsigned turn = 0u; turn < 4u; ++turn) probe.turn();
    SDeviceRequest request;
    request.instance = instance.generation;
    request.device = original.generation;
    request.purposes = ((scenario == 10u) || (scenario == 12u)) ? k_purpose_graphics : k_purpose_compute;
    if (failed) request.limits.calls = 1u;
    if (incoming_close)
    {
        probe.device_return_busy = true;
        bridge.change(bridge.context, 2u);
        for (unsigned turn = 0u; window.pending() && (turn < 2000u); ++turn) probe.turn();
        TEST_EXPECT(test, !SDevicePeerTestAccess::grant_closing(owner) && SDevicePeerTestAccess::live(owner));
    }
    probe.device_result_busy = output_pressure;
    TEST_EXPECT(test, (probe.prep.devices().control(EControl::ensure, request) == EDeviceOutcome::success));
    if (cancelled) TEST_EXPECT(test, probe.prep.devices().cancel());
    if (pending_close)
    {
        for (unsigned turn = 0u; !SDevicePeerTestAccess::preflight(owner) && (turn < 2000u); ++turn) probe.turn();
        TEST_EXPECT(test, SDevicePeerTestAccess::preflight(owner));
        probe.device_return_busy = true;
        bridge.change(bridge.context, 2u);
    }
    if (output_pressure)
    {
        for (unsigned turn = 0u; !SDevicePeerTestAccess::result_pending(owner) && (turn < 2000u); ++turn) probe.turn();
        TEST_EXPECT(test, (SDevicePeerTestAccess::result_pending(owner) &&
            (SDevicePeerTestAccess::result(owner).failure.outcome == EDeviceOutcome::success)));
        TEST_EXPECT(test, !probe.prep.devices().take_result(result));
        bridge.change(bridge.context, 2u);
    }
    else
    {
        TEST_EXPECT(test, finish_device(probe, result));
        const EDeviceOutcome expected = failed ? EDeviceOutcome::limit :
            (cancelled ? EDeviceOutcome::cancelled : EDeviceOutcome::success);
        TEST_EXPECT(test, ((result.failure.outcome == expected) && (result.generation == original.generation) &&
            !result.old_retired && (device_tests::created_devices() == 1u) && !device_tests::destroyed_devices()));
        if (!pending_close && !incoming_close)
        {
            SDeviceAccess observed;
            TEST_EXPECT(test, probe.prep.devices().query(&copy_device_access, &observed));
            TEST_EXPECT(test, ((std::memcmp(&original, &observed, sizeof(original)) == 0) &&
                (SDevicePeerTestAccess::grant(owner) == grant)));
        }
    }
    probe.device_return_busy = false;
    for (unsigned turn = 0u; turn < 4u; ++turn) probe.turn();
    if (replacement)
    {
        request.purposes = device_purposes(k_purpose_presentation);
        TEST_EXPECT(test, (probe.prep.devices().control(EControl::transition, request) == EDeviceOutcome::success));
        TEST_EXPECT(test, (finish_device(probe, result) && (result.failure.outcome == EDeviceOutcome::success) &&
            result.old_retired && (result.generation == 2u) && (device_tests::created_devices() == 2u) &&
            (device_tests::destroyed_devices() == 1u)));
        TEST_EXPECT(test, (probe.prep.devices().request_access(instance.generation, result.generation) == EDeviceOutcome::success));
        bool held{};
        SDeviceAccess replacement_access;
        for (unsigned turn = 0u; !held && (turn < 80u); ++turn)
        {
            probe.turn();
            held = probe.prep.devices().query(&copy_device_access, &replacement_access);
        }
        TEST_EXPECT(test, (held && (replacement_access.generation == 2u)));
    }
    if (native_loss)
    {
        request = {};
        request.instance = instance.generation;
        request.device = original.generation;
        request.purposes = device_purposes(k_purpose_presentation);
        probe.device_return_busy = true;
        device_tests::lose_surface(true);
        TEST_EXPECT(test, (probe.prep.devices().control(EControl::ensure, request) == EDeviceOutcome::success));
        for (unsigned turn = 0u; !window.closing() && (turn < 2000u); ++turn) probe.turn();
        TEST_EXPECT(test, window.closing());
        probe.device_return_busy = false;
        TEST_EXPECT(test, finish_device(probe, result));
        TEST_EXPECT(test, ((result.failure.outcome == EDeviceOutcome::surface_lost) &&
            (result.failure.native == VK_ERROR_SURFACE_LOST_KHR) && result.cleanup_complete));
        device_tests::lose_surface(false);
    }
    else if (!pending_close && !incoming_close && !output_pressure) bridge.change(bridge.context, 2u);
    for (unsigned turn = 0u; window.pending() && (turn < 2000u); ++turn) probe.turn();
    TEST_EXPECT(test, (!window.pending() && !window.surface() && SDevicePeerTestAccess::live(owner)));
    if (output_pressure)
    {
        TEST_EXPECT(test, (SDevicePeerTestAccess::result_pending(owner) && !probe.prep.devices().take_result(result)));
        probe.device_result_busy = false;
        TEST_EXPECT(test, (finish_device(probe, result) && (result.failure.outcome == EDeviceOutcome::success) &&
            (result.generation == original.generation) && !result.old_retired));
    }
    SDeviceAccess observed;
    TEST_EXPECT(test, probe.prep.devices().query(&copy_device_access, &observed));
    if (!replacement)
    {
        TEST_EXPECT(test, ((std::memcmp(&original, &observed, sizeof(original)) == 0) &&
            (SDevicePeerTestAccess::grant(owner) == grant) && !device_tests::destroyed_devices()));
    }
    bridge.change(bridge.context, 5u);
    for (unsigned turn = 0u; turn < 8u; ++turn) probe.turn();
    bridge.change(bridge.context, 7u);
    if (replacement)
    {
        TEST_EXPECT(test, (device_tests::destroyed_devices() == 1u) && (observed.generation == 2u));
        device_tests::headless_setup();
        request = {};
        request.instance = instance.generation;
        request.device = observed.generation;
        request.purposes = k_purpose_compute;
        TEST_EXPECT(test, (probe.prep.devices().control(EControl::transition, request) == EDeviceOutcome::success));
        TEST_EXPECT(test, (finish_device(probe, result) && (result.failure.outcome == EDeviceOutcome::success) &&
            (result.generation == 3u) && (device_tests::created_devices() == 3u)));
        for (unsigned turn = 0u; turn < 4u; ++turn) probe.turn();
        request.device = result.generation;
        request.purposes = k_purpose_graphics;
        TEST_EXPECT(test, (probe.prep.devices().control(EControl::ensure, request) == EDeviceOutcome::success));
        TEST_EXPECT(test, (finish_device(probe, result) && (result.failure.outcome == EDeviceOutcome::success) &&
            (result.generation == 3u) && !result.old_retired && (device_tests::created_devices() == 3u)));
    }
    if (scenario == 12u)
    {
        // A retained device still participates in the parent instance drain.
        TEST_EXPECT(test, (owner.begin(EControl::retire, instance.generation, {}) == EOutcome::success));
        SMessage retired;
        bool complete{};
        for (unsigned turn = 0u; !complete && (turn < 2000u); ++turn)
        {
            probe.turn();
            complete = owner.take_result(retired);
        }
        TEST_EXPECT(test, (complete && (retired.outcome == EOutcome::success) && !SDevicePeerTestAccess::live(owner)));
    }
    std::printf("Device reuse/close scenario %u: replacement %u generation %llu creates %u destroys %u\n",
        scenario, static_cast<unsigned>(replacement), static_cast<unsigned long long>(result.generation),
        device_tests::created_devices(), device_tests::destroyed_devices());
}

bool native_window_pending(const COwnerPeer& owner) noexcept
{
    return SDevicePeerTestAccess::window(owner).native_pending();
}

static void window_setup_fault(SProbe& probe, COwnerPeer& owner, const SDeviceWindowBridge& bridge,
    const unsigned scenario, SDeviceRequest request)
{
    tests::TTestContext& test = probe.test;
    const CWindowSession& window = SDevicePeerTestAccess::window(owner);
    SDeviceResult result;
    const auto until = [&](const auto& ready)
    {
        for (unsigned turn = 0u; !ready() && (turn < 2000u); ++turn) probe.turn();
        TEST_EXPECT(test, ready());
    };
    const auto change = [&](const unsigned action) { bridge.change(bridge.context, action); };
    const auto cancel = [&]()
    {
        TEST_EXPECT(test, probe.prep.devices().cancel());
        TEST_EXPECT(test, probe.prep.service(probe.communication, { 71u }, false, probe.dependency));
        TEST_EXPECT(test, !probe.pods.empty());
        if (!probe.pods.empty())
        {
            TEST_EXPECT(test, owner.receive(probe.pods.front(), false));
            probe.pods.erase(probe.pods.begin());
        }
    };
    if ((scenario >= 41u) && (scenario <= 43u))
    {
        until([&]() { return SDevicePeerTestAccess::stale_target(owner, scenario); });
        TEST_EXPECT(test, SDevicePeerTestAccess::invalidate_target(owner, scenario));
    }
    if (scenario == 39u)
    {
        until([&]() { return window.ready() && window.native_pending() && !window.open(); });
        for (unsigned i = 0u; i < 8u; ++i) probe.turn();
        TEST_EXPECT(test, !window.surface() && !device_tests::support_calls());
        change(9u);
    }
    if (scenario == 26u)
    {
        until([&]() { return window.surface() != VK_NULL_HANDLE; });
        for (unsigned i = 0u; i < 8u; ++i) probe.turn();
        TEST_EXPECT(test, !window.open() && !device_tests::support_calls());
        change(9u);
    }
    if ((scenario == 27u) || (scenario == 28u) || (scenario == 32u))
    {
        until([&]() { return SDevicePeerTestAccess::candidate_created(owner); });
        if (scenario == 27u) change(2u);
        if (scenario == 28u)
        {
            change(8u);
            for (unsigned i = 0u; i < 8u; ++i) probe.turn();
            TEST_EXPECT(test, SDevicePeerTestAccess::candidate_created(owner) && !window.open());
            change(9u);
        }
        if (scenario == 32u) cancel();
    }
    if (scenario == 29u)
    {
        until([&]() { return SDevicePeerTestAccess::preflight(owner); });
        TEST_EXPECT(test, device_tests::support_calls() == 3u);
        device_tests::exclude_first_device();
        change(0u);
    }
    if ((scenario >= 35u) && (scenario <= 38u))
    {
        probe.device_result_busy = true;
        until([&]() { return SDevicePeerTestAccess::result_pending(owner); });
        const unsigned calls = device_tests::support_calls();
        change(0u);
        until([&]() { return SDevicePeerTestAccess::reselecting(owner); });
        TEST_EXPECT(test, !SDevicePeerTestAccess::live(owner) && (device_tests::destroyed_devices() == 1u));
        if (scenario == 35u) change(2u);
        if (scenario == 36u) cancel();
        if (scenario == 37u) SDevicePeerTestAccess::exhaust_device_generation(owner);
        probe.device_result_busy = false;
        if (scenario <= 36u)
        {
            until([&]() { return !window.pending(); });
            TEST_EXPECT(test, device_tests::support_calls() == calls);
        }
    }
    if (scenario == 33u)
    {
        probe.device_result_busy = true;
        until([&]() { return SDevicePeerTestAccess::result_pending(owner); });
        change(2u);
        until([&]() { return !window.pending(); });
        probe.device_result_busy = false;
    }
    TEST_EXPECT(test, finish_device(probe, result));
    TEST_EXPECT(test, result.cleanup_complete);
    if ((scenario == 26u) || (scenario == 28u) || (scenario == 29u) || (scenario == 30u) ||
        (scenario == 31u) || (scenario == 38u) || (scenario == 39u) || (scenario == 40u))
    {
        TEST_EXPECT(test, (result.failure.outcome == EDeviceOutcome::success) && window.open() && result.generation);
        if (scenario == 38u)
        {
            TEST_EXPECT(test, (result.generation == 2u) && (result.observation == window.binding().revision) &&
                (result.configuration.extent.width == 1280u));
        }
        if (scenario == 29u)
        {
            TEST_EXPECT(test, (result.candidate_count == 2u) && (result.selected.local == 2u) &&
                (result.candidates[0].eligibility == EEligibility::ineligible) &&
                (result.candidates[1].eligibility == EEligibility::eligible) &&
                (result.observation == window.binding().revision) && (result.configuration.extent.width == 1280u));
        }
        if ((scenario == 30u) || (scenario == 31u) || (scenario == 40u))
        {
            const SSurfaceBinding original_binding = window.binding();
            request.device = result.generation;
            TEST_EXPECT(test, probe.prep.devices().request_access(request.instance, request.device) == EDeviceOutcome::success);
            SDeviceAccess original;
            for (unsigned i = 0u; !original.device && (i < 100u); ++i)
            {
                probe.turn();
                (void)probe.prep.devices().query(&copy_device_access, &original);
            }
            TEST_EXPECT(test, original.device && (window.next_wake() != UINT64_MAX));
            change((scenario == 30u) ? 14u : 2u);
            until([&]() { return !window.pending(); });
            TEST_EXPECT(test, !window.native_pending() && !device_tests::destroyed_devices());
            if (scenario == 30u)
            {
                TEST_EXPECT(test, window.outcome() == EDeviceOutcome::query_failed);
            }
            else
            {
                change(7u);
                if (scenario == 31u) device_tests::surface_support(2u, false);
                const unsigned calls = device_tests::support_calls();
                TEST_EXPECT(test, probe.prep.devices().control(EControl::ensure, request) == EDeviceOutcome::success);
                const EDeviceOutcome expected = (scenario == 31u) ?
                    EDeviceOutcome::device_transition_required : EDeviceOutcome::query_failed;
                TEST_EXPECT(test, finish_device(probe, result) && (result.failure.outcome == expected) &&
                    !window.pending() && (result.generation == request.device) && !result.old_retired);
                if (scenario == 40u)
                {
                    TEST_EXPECT(test, !result.failure.has_native && !result.surface &&
                        (result.window != original_binding.window) && (device_tests::support_calls() == calls));
                    for (unsigned i = 0u; i < 8u; ++i) probe.turn();
                    TEST_EXPECT(test, probe.prep.devices().control(EControl::ensure, request) == EDeviceOutcome::success);
                    TEST_EXPECT(test, finish_device(probe, result) && (result.failure.outcome == EDeviceOutcome::success) &&
                        (result.generation == request.device) && (result.surface > original_binding.surface) &&
                        (result.window != original_binding.window) && (device_tests::created_devices() == 1u));
                }
            }
            SDeviceAccess held;
            TEST_EXPECT(test, probe.prep.devices().query(&copy_device_access, &held) &&
                !std::memcmp(&original, &held, sizeof(held)));
            if (scenario == 31u)
            {
                for (unsigned i = 0u; i < 8u; ++i) probe.turn();
                TEST_EXPECT(test, probe.prep.devices().control(EControl::transition, request) == EDeviceOutcome::success);
                TEST_EXPECT(test, finish_device(probe, result) && (result.failure.outcome == EDeviceOutcome::success) &&
                    result.old_retired && (result.generation > request.device) && (result.enabled.queues.present == 2u));
            }
        }
    }
    else
    {
        TEST_EXPECT(test, !window.pending() && !window.native_pending());
        if ((scenario >= 41u) && (scenario <= 43u))
        {
            TEST_EXPECT(test, (result.failure.outcome == EDeviceOutcome::stale) && !result.failure.has_native &&
                (result.failure.native == VK_SUCCESS) && !result.failure.operation && result.failure.calls &&
                !result.generation && !device_tests::created_devices());
        }
        else if (scenario == 21u)
        {
            TEST_EXPECT(test, (result.failure.outcome == EDeviceOutcome::query_failed) && !result.failure.has_native &&
                result.failure.operation && !device_tests::support_calls());
        }
        else if (scenario == 22u)
        {
            TEST_EXPECT(test, (result.failure.outcome == EDeviceOutcome::dispatch_failed) && !result.failure.has_native &&
                result.failure.operation && !std::strcmp(result.failure.operation, "vkDestroySurfaceKHR"));
        }
        else if (scenario == 23u)
        {
            TEST_EXPECT(test, (result.failure.outcome == EDeviceOutcome::creation_failed) && result.failure.has_native &&
                (result.failure.native == VK_ERROR_OUT_OF_HOST_MEMORY));
        }
        else if (scenario == 37u)
        {
            TEST_EXPECT(test, (result.failure.outcome == EDeviceOutcome::exhausted) && !result.generation &&
                (device_tests::created_devices() == 1u));
        }
        else if (scenario == 34u)
        {
            TEST_EXPECT(test, (result.failure.outcome == EDeviceOutcome::creation_failed) && !result.failure.has_native &&
                (result.window_status == static_cast<std::uint32_t>(services::EServiceStatus::native_failure)));
        }
        else
        {
            TEST_EXPECT(test, (result.failure.outcome == EDeviceOutcome::cancelled) && !result.failure.has_native);
            TEST_EXPECT(test, !result.generation);
        }
    }
}

void device_window_cases(tests::TTestContext& test, const SDeviceWindowBridge& bridge, const unsigned scenario)
{
    SProbe probe{ test };
    probe.window_bridge = &bridge;
    device_audit_dispatch = controlled_setup();
    device_creation_dispatch = device_tests::controlled_dispatch(test);
    device_tests::presentation_setup();
    if (scenario == 29u) controlled_competitors();
    if (scenario == 31u) controlled_session_capability(0u);
    device_surface_dispatch = bridge.surface;
    vulkan_tests::driver() = {};
    vulkan_tests::driver().khr = true;
    vulkan_tests::driver().supplementary = &device_supplement;
    const SLoader loader = vulkan_tests::loader(native_loader().backend);
    COwnerPeer owner{ loader, probe.owner_communication };
    probe.device_owner = &owner;
    owner.activate({ { 71u }, { 9u }, { 10u } });
    TEST_EXPECT(test, (owner.begin(EControl::ensure, 0u, { EProfile::presentation, EDiagnostics::off }) == EOutcome::success));
    SMessage instance;
    bool created{};
    for (unsigned turn = 0u; !created && (turn < 40u); ++turn)
    {
        bool continuation{};
        TEST_EXPECT(test, owner.service_local(continuation));
        created = owner.take_result(instance);
    }
    TEST_EXPECT(test, (created && (instance.outcome == EOutcome::success)));
    SDeviceRequest request;
    request.instance = instance.generation;
    request.purposes = ((scenario == 3u) || (scenario == 8u)) ? k_purpose_mask : device_purposes(k_purpose_presentation);
    TEST_EXPECT(test, (probe.prep.devices().control(EControl::ensure, request) == EDeviceOutcome::success));
    SDeviceResult result;
    const CWindowSession& window = SDevicePeerTestAccess::window(owner);
    if (scenario >= 21u) window_setup_fault(probe, owner, bridge, scenario, request);
    else TEST_EXPECT(test, finish_device(probe, result));
    if (scenario == 4u)
    {
        TEST_EXPECT(test, ((result.failure.outcome == EDeviceOutcome::cancelled) && !result.failure.has_native && result.cleanup_complete &&
            !result.generation && !window.pending() && !device_tests::created_devices()));
    }
    else if (scenario < 21u)
    {
        TEST_EXPECT(test, ((result.failure.outcome == EDeviceOutcome::success) && (result.generation == 1u) &&
            window.ready() && window.surface()));
        const SSurfaceBinding binding = window.binding();
        TEST_EXPECT(test, (probe.prep.devices().request_access(instance.generation, result.generation) == EDeviceOutcome::success));
        const auto query = [](void* const cookie, const SDeviceAccess& access) noexcept
        {
            tests::TTestContext& context = *static_cast<tests::TTestContext*>(cookie);
            TEST_EXPECT(context, (access.device && access.resolve && (access.generation == 1u)));
            return true;
        };
        bool held{};
        for (unsigned turn = 0u; !held && (turn < 2000u); ++turn)
        {
            probe.turn();
            held = probe.prep.devices().query(query, &test);
        }
        TEST_EXPECT(test, held);
        if (scenario >= 9u) device_window_reuse(probe, owner, bridge, scenario, instance, result);
        else if ((scenario == 3u) || (scenario == 5u))
        {
            bridge.change(bridge.context, (scenario == 3u) ? 2u : 3u);
            for (unsigned turn = 0u; window.pending() && (turn < 2000u); ++turn) probe.turn();
            TEST_EXPECT(test, (!window.pending() && !window.surface() && vulkan_tests::driver().live));
            TEST_EXPECT(test, SDevicePeerTestAccess::live(owner));
            TEST_EXPECT(test, probe.prep.devices().query(query, &test));
        }
        else if (scenario >= 6u)
        {
            bridge.change(bridge.context, 4u);
            const std::uint64_t original_grant = SDevicePeerTestAccess::grant(owner);
            request.device = result.generation;
            TEST_EXPECT(test, (probe.prep.devices().control(EControl::transition, request) == EDeviceOutcome::success));
            const bool committed = scenario == 7u;
            for (unsigned turn = 0u; !SDevicePeerTestAccess::surface_rechecking(owner, committed) && (turn < 2000u); ++turn)
            {
                probe.turn();
            }
            TEST_EXPECT(test, SDevicePeerTestAccess::surface_rechecking(owner, committed));
            device_tests::lose_surface(true);
            TEST_EXPECT(test, finish_device(probe, result));
            TEST_EXPECT(test, ((result.failure.outcome == EDeviceOutcome::surface_lost) &&
                (result.failure.native == VK_ERROR_SURFACE_LOST_KHR) && result.failure.operation &&
                (std::strcmp(result.failure.operation, "vkGetPhysicalDeviceSurfaceSupportKHR") == 0) &&
                result.cleanup_complete && !window.pending() && !window.surface() && vulkan_tests::driver().live &&
                (result.old_retired == static_cast<std::uint32_t>(committed)) && (result.generation == (committed ? 0u : 1u)) &&
                (result.provider == binding.provider) && (result.window == binding.window) && !result.surface));
            TEST_EXPECT(test, (probe.prep.devices().query(query, &test) == !committed));
            if (!committed)
            {
                TEST_EXPECT(test, ((SDevicePeerTestAccess::grant(owner) == original_grant) && !device_tests::destroyed_devices()));
            }
            for (unsigned turn = 0u; turn < 8u; ++turn) probe.turn();
            TEST_EXPECT(test, (device_tests::created_devices() == 1u));
            bridge.change(bridge.context, 5u); // Local terminal preceded independent input quiescence.
            for (unsigned turn = 0u; turn < 8u; ++turn) probe.turn();
            bridge.change(bridge.context, 7u); // Platform alone establishes actual no-window.
            device_tests::lose_surface(false);
            request.device = result.generation;
            TEST_EXPECT(test, (probe.prep.devices().control(EControl::ensure, request) == EDeviceOutcome::success));
            TEST_EXPECT(test, finish_device(probe, result));
            TEST_EXPECT(test, ((result.failure.outcome == EDeviceOutcome::success) && result.generation &&
                (result.provider == binding.provider) && (result.window != binding.window) && (result.surface > binding.surface) &&
                (result.configuration.extent.width == 1024u) && (result.configuration.extent.height == 576u)));
            {
                const SSurfaceBinding fresh = window.binding();
                SDeviceRequest status;
                status.instance = instance.generation;
                status.device = result.generation;
                for (unsigned turn = 0u; turn < 4u; ++turn) probe.turn();
                TEST_EXPECT(test, (probe.prep.devices().control(EControl::status, status) == EDeviceOutcome::success));
                TEST_EXPECT(test, finish_device(probe, result));
                TEST_EXPECT(test, ((result.failure.outcome == EDeviceOutcome::success) && (result.generation == status.device) &&
                    (result.provider == fresh.provider) && (result.window == fresh.window) && (result.surface == fresh.surface) &&
                    (result.observation == fresh.revision)));
                if (!committed)
                {
                    TEST_EXPECT(test, ((result.configuration.format.format == VK_FORMAT_UNDEFINED) &&
                        !result.configuration.extent.width && !result.configuration.extent.height && !result.drawable_pending &&
                        (SDevicePeerTestAccess::grant(owner) == original_grant) && (device_tests::created_devices() == 1u)));
                }
                else
                {
                    TEST_EXPECT(test, ((result.configuration.format.format != VK_FORMAT_UNDEFINED) &&
                        (result.configuration.extent.width == 1024u) && (result.configuration.extent.height == 576u) &&
                        !result.drawable_pending));
                }
            }
        }
        else
        {
            bridge.change(bridge.context, 4u); // Desktop input borrows the discovered identity directly.
            request.device = result.generation;
            device_tests::fail_creation(scenario == 0u);
            TEST_EXPECT(test, (probe.prep.devices().control(EControl::transition, request) == EDeviceOutcome::success));
            if (scenario)
            {
                const bool committed = scenario == 2u;
                for (unsigned turn = 0u; !SDevicePeerTestAccess::surface_rechecking(owner, committed) && (turn < 2000u); ++turn)
                {
                    probe.turn();
                }
                TEST_EXPECT(test, SDevicePeerTestAccess::surface_rechecking(owner, committed));
                // Discard the stale recheck before polling it. Fresh selection
                // records the negative and skips dependent Vulkan calls.
                const unsigned before = device_tests::support_calls();
                const unsigned dependent = device_tests::dependent_calls();
                device_tests::surface_support(k_no_queue, false);
                bridge.change(bridge.context, 0u);
                TEST_EXPECT(test, finish_device(probe, result));
                TEST_EXPECT(test, (device_tests::support_calls() == (before + 1u)) &&
                    (device_tests::dependent_calls() == dependent) && (result.candidate_count == 1u) &&
                    (result.candidates[0].failure.outcome == EDeviceOutcome::ineligible) &&
                    result.candidates[0].failure.has_native && (result.candidates[0].failure.native == VK_SUCCESS));
                device_tests::surface_support(0u, false);
            }
            else TEST_EXPECT(test, finish_device(probe, result));
            TEST_EXPECT(test, ((result.failure.outcome == ((scenario == 0u) ? EDeviceOutcome::creation_failed : EDeviceOutcome::absent)) &&
                result.cleanup_complete && (result.previous == 1u) && (result.old_retired == (scenario != 1u)) &&
                (result.generation == ((scenario == 1u) ? 1u : 0u))));
            for (unsigned turn = 0u; turn < 8u; ++turn) probe.turn();
            const SSurfaceBinding retained = window.binding();
            TEST_EXPECT(test, (window.ready() && window.surface() && (retained.provider == binding.provider) &&
                (retained.window == binding.window) && (retained.surface == binding.surface) && vulkan_tests::driver().live));
            device_tests::fail_creation(false);
            request.device = result.generation;
            bridge.change(bridge.context, 1u); // A coherent minimized observation still permits device setup.
            for (unsigned turn = 0u; turn < 8u; ++turn) probe.turn();
            TEST_EXPECT(test, (probe.prep.devices().control(EControl::ensure, request) == EDeviceOutcome::success));
            TEST_EXPECT(test, finish_device(probe, result));
            TEST_EXPECT(test, ((result.failure.outcome == EDeviceOutcome::success) && result.generation && result.drawable_pending &&
                (result.provider == binding.provider) && (result.window == binding.window) && (result.surface == binding.surface)));
            if (scenario == 1u)
            {
                SDeviceRequest status;
                status.instance = instance.generation;
                status.device = result.generation;
                for (unsigned turn = 0u; turn < 4u; ++turn) probe.turn();
                TEST_EXPECT(test, (probe.prep.devices().control(EControl::status, status) == EDeviceOutcome::success));
                TEST_EXPECT(test, finish_device(probe, result));
                TEST_EXPECT(test, ((result.failure.outcome == EDeviceOutcome::success) && (result.generation == 1u) &&
                    (result.surface == binding.surface) && (result.observation == window.binding().revision) &&
                    (result.configuration.format.format == VK_FORMAT_UNDEFINED) && !result.drawable_pending));
            }
            bridge.change(bridge.context, 6u);
        }
    }
    probe.prep.close();
    owner.close();
    for (unsigned turn = 0u; (owner.pending() || probe.prep.pending() || !probe.pods.empty() || !probe.replies.empty()) && (turn < 2000u); ++turn)
    {
        probe.turn();
    }
    TEST_EXPECT(test, (!owner.pending() && !probe.prep.pending() && !window.pending() && !vulkan_tests::driver().live));
    const unsigned failed_creates = (scenario == 0u) ? 1u : 0u;
    TEST_EXPECT(test, (device_tests::destroyed_devices() == (device_tests::created_devices() - failed_creates)));
    device_surface_dispatch = nullptr;
}

void pipeline_geometry_comparison(tests::TTestContext& test, SBaselineComparison& result, const unsigned variant);

static void session_review_schedule(SProbe& probe, COwnerPeer& owner, const SDeviceWindowBridge& bridge,
    const SDeviceRequest& request, const std::uint64_t resource, const unsigned scenario)
{
    tests::TTestContext& test = probe.test;
    CSessionPrep& session = probe.prep.session();
    CSessionOwner& native = SDevicePeerTestAccess::session(owner);
    unsigned turns{};
    const auto turn = [&]()
    {
        const unsigned calls = session_tests::calls();
        probe.turn();
        // A queued message and service_async are separate bounded invocations.
        TEST_EXPECT(test, ((session_tests::calls() - calls) <= (probe.device_worker ? 8u : 7u)));
        if (!(++turns & 15u)) std::this_thread::sleep_for(std::chrono::milliseconds{ 1 });
    };
    const auto until = [&](const auto& condition)
    {
        for (unsigned step = 0u; !condition() && (step < 6000u); ++step) turn();
        TEST_EXPECT(test, condition());
    };
    if (scenario == 94u)
    {
        // Refusal does not implicitly close the session. Check the fixture
        // requests stop itself while the original grant still protects it.
        session_tests::control(1u);
        TEST_EXPECT(test, (session.start(resource, request, 0u) == ESessionOutcome::success));
        until([&]() { return session_tests::presents() == 1u; });
        const std::uint64_t grant = SDevicePeerTestAccess::grant(owner);
        SDeviceRequest refused = request;
        refused.device = SSessionTestAccess::start(session).device;
        refused.limits.calls = 1u;
        TEST_EXPECT(test, (probe.prep.devices().control(EControl::transition, refused) == EDeviceOutcome::success));
        SBaselineTestAccess::transition_fixture(probe.prep, resource);
        until([&]() { return SBaselineTestAccess::transition_refused(probe.prep); });
        TEST_EXPECT(test, (session.status().closing && native.native_pending() && !SDevicePeerTestAccess::draining(owner) &&
            (SDevicePeerTestAccess::grant(owner) == grant) && !device_tests::destroyed_devices()));
        SBaselineTestAccess::discard_session_fixture(probe.prep);
        session_tests::control(13u);
        until([&]() { return session.status().result_ready; });
        SSessionResult stopped;
        TEST_EXPECT(test, (session.take_result(stopped) && (stopped.outcome == ESessionOutcome::success) &&
            stopped.session_cleanup_complete && (stopped.graphics_completed == 1u) && (stopped.presentation_released == 1u)));
        TEST_EXPECT(test, (probe.prep.pipelines().withdraw(resource) == EPipelineOutcome::success));
        until([&]() { return !probe.prep.pipelines().pending() && !session.pending() && !native.pending(); });
        probe.prep.devices().return_access();
        until([&]() { return !SDevicePeerTestAccess::grant(owner); });
        TEST_EXPECT(test, (SDevicePeerTestAccess::live(owner) && !session_tests::live()));
        return;
    }
    if ((scenario == 92u) || (scenario == 93u))
    {
        const bool lost_device = scenario == 93u;
        CDevicePrep& devices = probe.prep.devices();
        const CWindowSession& window = SDevicePeerTestAccess::window(owner);
        const SSurfaceBinding old = window.binding();
        const std::uint64_t grant = SDevicePeerTestAccess::grant(owner);
        SDeviceAccess original;
        TEST_EXPECT(test, (grant && window.surface() && devices.query(&copy_device_access, &original)));
        session_tests::control(1u);
        TEST_EXPECT(test, (session.start(resource, request, 0u) == ESessionOutcome::success));
        until([&]() { return session_tests::presents() == 1u; });
        session_tests::control(lost_device ? 9u : 17u);
        session_tests::control(13u);
        SSessionResult result;
        if (lost_device)
        {
            until([&]() { return session.status().result_ready; });
            TEST_EXPECT(test, (session.take_result(result) && (result.outcome == ESessionOutcome::device_lost) &&
                (result.first_failure.operation == ESessionCall::submit) && (result.first_failure.native == VK_ERROR_DEVICE_LOST) &&
                (result.accepted_presents == 1u) && result.session_cleanup_complete));
            until([&]() { return !SDevicePeerTestAccess::live(owner) && !session.pending() && !native.pending(); });
            TEST_EXPECT(test, (!devices.query(&copy_device_access, &original) && !owner.pipelines().acquire(resource) &&
                (device_tests::destroyed_devices() == 1u) && !session_tests::live()));
            TEST_EXPECT(test, (session.start(resource, request, 1u) == ESessionOutcome::needs_prepare));
            return;
        }

        // A successful present first releases image zero for reuse. The next
        // present enqueues its wait but loses the surface. Hold that proof.
        until([&]() { return window.closing() && (SSessionTestAccess::result(native).graphics_completed == 2u); });
        for (unsigned step = 0u; step < 160u; ++step) turn();
        const SSessionResult& held = SSessionTestAccess::result(native);
        TEST_EXPECT(test, ((held.outcome == ESessionOutcome::surface_lost) && (held.accepted_presents == 1u) &&
            (held.presentation_released == 1u) && (held.submitted == 2u) && (held.acquired == 2u) &&
            (session_tests::presents() == 2u) && (session_tests::draws() == 2u) && session_tests::live()));
        TEST_EXPECT(test, (native.native_pending() && native.uses(resource) && window.surface() && window.native_pending() &&
            (window.surface_generation() == old.surface) && !window.open() && !session.status().result_ready &&
            (SDevicePeerTestAccess::grant(owner) == grant) && SDevicePeerTestAccess::live(owner) &&
            !device_tests::destroyed_devices() && pipeline_tests::live_native_children()));
        bridge.change(bridge.context, 15u);
        TEST_EXPECT(test, (session.start(resource, request, 1u) == ESessionOutcome::busy));
        session_tests::control(14u);
        until([&]() { return session.status().result_ready && !window.pending(); });
        TEST_EXPECT(test, (session.take_result(result) && (result.outcome == ESessionOutcome::surface_lost) &&
            (result.first_failure.operation == ESessionCall::present) && (result.first_failure.native == VK_ERROR_SURFACE_LOST_KHR) &&
            (result.cleanup_failure.operation == ESessionCall::none) && result.session_cleanup_complete &&
            (result.graphics_completed == 2u) && (result.presentation_released == 2u) && (result.accepted_presents == 1u) &&
            !window.surface() && !session_tests::live()));
        until([&]() { return !session.pending() && !native.pending(); });
        for (unsigned step = 0u; step < 80u; ++step) turn();
        SDeviceAccess current;
        TEST_EXPECT(test, (!window.pending() && devices.query(&copy_device_access, &current) &&
            !std::memcmp(&original, &current, sizeof(current)) && (SDevicePeerTestAccess::grant(owner) == grant)));
        bridge.change(bridge.context, 7u);
        session_tests::control(7u);
        const unsigned support = device_tests::support_calls();
        SDeviceRequest setup = request;
        setup.device = original.generation;
        SDeviceResult restored;
        TEST_EXPECT(test, ((devices.control(EControl::ensure, setup) == EDeviceOutcome::success) && finish_device(probe, restored)));
        TEST_EXPECT(test, ((restored.failure.outcome == EDeviceOutcome::success) && restored.cleanup_complete &&
            !restored.old_retired && (restored.generation == original.generation) && (restored.provider == old.provider) &&
            restored.window && (restored.window != old.window) && (restored.surface > old.surface) && restored.observation &&
            (device_tests::support_calls() > support) && window.open() && (device_tests::created_devices() == 1u)));

        // The old descriptor is still locally prepared. Its stale surface
        // binding must fail on Rendering even if the native XID was reused.
        const unsigned calls = session_tests::calls();
        TEST_EXPECT(test, (session.start(resource, request, 1u) == ESessionOutcome::success));
        until([&]() { return session.status().result_ready; });
        TEST_EXPECT(test, (session.take_result(result) && (result.outcome == ESessionOutcome::closing) &&
            !result.swapchain_generation && !result.acquired && (session_tests::calls() == calls)));
        until([&]() { return !session.pending() && !native.pending(); });
        TEST_EXPECT(test, (probe.prep.pipelines().withdraw(resource) == EPipelineOutcome::success));
        until([&]() { return !probe.prep.pipelines().pending(); });
        CBakedDocumentBlock sources;
        bundle::CBundleView view;
        shader::CCompileRequest compile;
        TEST_EXPECT(test, pipeline_tests::inputs(sources, view, compile));
        TEST_EXPECT(test, (probe.prep.pipelines().prepare(2u, setup, std::move(sources)) == EPipelineOutcome::success));
        SPipelineResult fresh;
        bool copied{};
        until([&]() { copied |= probe.prep.pipelines().take_result(fresh); return copied; });
        TEST_EXPECT(test, (fresh.created && fresh.accepted && (fresh.resource != resource) &&
            (fresh.outcome == EPipelineOutcome::success) && (SDevicePeerTestAccess::grant(owner) == grant)));
        TEST_EXPECT(test, (session.start(fresh.resource, setup, 1u) == ESessionOutcome::success));
        until([&]() { return session.status().result_ready; });
        TEST_EXPECT(test, (session.take_result(result) && (result.outcome == ESessionOutcome::success) &&
            (result.binding.window == restored.window) && (result.binding.surface == restored.surface) &&
            (result.resource == fresh.resource) && (session_tests::draws() == 3u) && (result.submitted == 1u) &&
            (result.accepted_presents == 1u) && (result.graphics_completed == 1u) && (result.presentation_released == 1u) &&
            result.session_cleanup_complete && !device_tests::destroyed_devices()));
        until([&]() { return !session.pending() && !native.pending(); });
        return;
    }
    if ((scenario >= 86u) && (scenario <= 88u))
    {
        session_tests::control(1u);
        session_tests::control(2u);
        TEST_EXPECT(test, (session.start(resource, request, 0u) == ESessionOutcome::success));
        until([&]() { return session_tests::presents() == 1u; });
        if (scenario == 86u)
        {
            bridge.change(bridge.context, 11u);
            until([&]() { return SSessionTestAccess::querying(native); });
        }
        bridge.change(bridge.context, (scenario == 88u) ? 8u : 1u);
        if (scenario == 88u)
        {
            std::uint64_t now{};
            TEST_EXPECT(test, (platform::threading::query_awake_nanoseconds(now).code == platform::threading::EWaitError::none));
            // Controlled absolute observation wait keeps the direct path
            // selected independently of scheduler timing during the slow call.
            SSessionTestAccess::observation_deadline(native, (now + 1000000000u));
        }
        const unsigned draws = session_tests::draws(), submits = session_tests::submits();
        session_tests::COverrunLog log{ test, "session-owner-overrun" };
        const unsigned calls = session_tests::calls();
        probe.owner_event(modules::EExecutionEvent::service_async, {}, nullptr, 0u);
        TEST_EXPECT(test, (session_tests::calls() == calls));
        session_tests::control(15u);
        until([&]() { return session_tests::delayed_calls() == 1u; });
        TEST_EXPECT(test, (native.native_pending() && SDevicePeerTestAccess::live(owner) &&
            (session_tests::draws() == draws) && (session_tests::submits() == submits) &&
            (session_tests::presents() == 1u) && !SSessionTestAccess::result(native).graphics_completed &&
            !SSessionTestAccess::result(native).presentation_released && (native.next_wake() <= 1000000u)));
        log.expect(test, SSessionTestAccess::result(native).session, 1u);
        TEST_EXPECT(test, session.stop());
        session_tests::control(3u);
        until([&]() { return session.status().result_ready; });
        SSessionResult result;
        TEST_EXPECT(test, (session.take_result(result) && result.session_cleanup_complete));
        until([&]() { return !session.pending() && !native.pending(); });
        modules::SExecutionNotification preparation;
        preparation.instance = { 8u };
        preparation.preparation = 389u;
        if (!(scenario & 1u))
        {
            preparation.first = { 9u };
            probe.owner_event(modules::EExecutionEvent::prepare_shutdown, preparation);
            preparation.first = { 10u };
            probe.worker_event(modules::EExecutionEvent::prepare_shutdown, preparation);
        }
        else
        {
            preparation.first = { 10u };
            probe.worker_event(modules::EExecutionEvent::prepare_shutdown, preparation);
            preparation.first = { 9u };
            probe.owner_event(modules::EExecutionEvent::prepare_shutdown, preparation);
        }
        until([&]()
        {
            return (probe.owner_progress.disposition == modules::EPreparationDisposition::complete) &&
                (probe.worker_progress.disposition == modules::EPreparationDisposition::complete);
        });
        probe.owner_event(modules::EExecutionEvent::stop);
        probe.worker_event(modules::EExecutionEvent::stop);
        TEST_EXPECT(test, (probe.owner_progress.work_complete && probe.worker_progress.work_complete));
        return;
    }
    if ((scenario >= 82u) && (scenario <= 85u))
    {
        if (scenario == 83u)
        {
            session_tests::control(1u);
            session_tests::control(2u);
        }
        if (scenario == 84u) probe.session_pressure[4] = 100000u;
        if (scenario == 85u) probe.session_pressure[3] = 100000u;
        TEST_EXPECT(test, (session.start(resource, request, 1u) == ESessionOutcome::success));
        if (scenario == 83u) until([&]() { return session_tests::presents() == 1u; });
        if (scenario == 84u) until([&]() { return session.status().result_ready; });
        if (scenario == 85u)
        {
            until([&]() { return session_tests::presents() && !native.native_pending(); });
            TEST_EXPECT(test, !session.status().result_ready);
        }
        SBaselineTestAccess::session_fixture(probe.prep, resource);
        probe.fixture_reply_busy = 100000u;
        modules::SExecutionNotification preparation;
        preparation.instance = { 8u };
        preparation.preparation = 289u;
        if (!(scenario & 1u))
        {
            preparation.first = { 9u };
            probe.owner_event(modules::EExecutionEvent::prepare_shutdown, preparation);
            preparation.first = { 10u };
            probe.worker_event(modules::EExecutionEvent::prepare_shutdown, preparation);
        }
        else
        {
            preparation.first = { 10u };
            probe.worker_event(modules::EExecutionEvent::prepare_shutdown, preparation);
            preparation.first = { 9u };
            probe.owner_event(modules::EExecutionEvent::prepare_shutdown, preparation);
        }
        for (unsigned step = 0u; step < 160u; ++step) turn();
        TEST_EXPECT(test, ((probe.worker_progress.disposition == modules::EPreparationDisposition::pending) &&
            probe.fixture_reply_attempts && !probe.fixture_reply_posts));
        TEST_EXPECT(test, (probe.prep.external_pending({ 72u }) && !probe.prep.external_pending({ 73u })));
        if (scenario == 83u)
        {
            TEST_EXPECT(test, (native.native_pending() && !device_tests::destroyed_devices()));
        }
        session_tests::control(3u);
        probe.session_pressure[3] = probe.session_pressure[4] = probe.fixture_reply_busy = 0u;
        const auto completed = [&]()
        {
            return (probe.owner_progress.disposition == modules::EPreparationDisposition::complete) &&
                (probe.worker_progress.disposition == modules::EPreparationDisposition::complete);
        };
        until(completed);
        TEST_EXPECT(test, ((probe.fixture_reply_posts == 1u) && !native.native_pending() && !session_tests::live()));
        TEST_EXPECT(test, !probe.prep.external_pending({ 72u }));
        if (!completed())
        {
            // Preserve the red assertions, then discard only the injected local
            // fixture state so the unchanged production owners can finish cleanup.
            TEST_EXPECT(test, (!native.native_pending() && !session_tests::live()));
            MV_LOG(info, "Controlled failed regression: discarding injected fixture state after native drain");
            if (!native.native_pending() && !session_tests::live())
            {
                SBaselineTestAccess::discard_session_fixture(probe.prep);
            }
            until(completed);
        }
        SSessionResult discarded;
        TEST_EXPECT(test, (!session.take_result(discarded) && !session.pending() && !native.pending()));
        probe.owner_event(modules::EExecutionEvent::stop);
        probe.worker_event(modules::EExecutionEvent::stop);
        TEST_EXPECT(test, (probe.owner_progress.work_complete && probe.worker_progress.work_complete));
        return;
    }
    if ((scenario == 80u) || (scenario == 81u))
    {
        session_tests::control(1u);
        TEST_EXPECT(test, (session.start(resource, request, 0u) == ESessionOutcome::success));
        until([&]() { return (scenario == 80u) ? SSessionTestAccess::before_submit(native) : SSessionTestAccess::before_present(native); });
        bridge.change(bridge.context, 11u);
        turn();
        bridge.change(bridge.context, 8u);
        for (unsigned step = 0u; step < 160u; ++step) turn();
        TEST_EXPECT(test, (native.native_pending() && !session_tests::presents()));
        session_tests::control(13u);
        until([&]() { return !session_tests::live(); });
        TEST_EXPECT(test, ((session_tests::submits() == 1u) && !session_tests::presents() &&
            (SSessionTestAccess::result(native).graphics_completed == 1u)));
        bridge.change(bridge.context, 9u);
        TEST_EXPECT(test, session.stop());
        until([&]() { return session.status().result_ready; });
        SSessionResult result;
        TEST_EXPECT(test, (session.take_result(result) && result.session_cleanup_complete));
        until([&]() { return !session.pending() && !native.pending(); });
        return;
    }
    if (scenario == 78u)
    {
        TEST_EXPECT(test, (session.start(resource, request, 1u) == ESessionOutcome::success));
        // Unrelated status and cancellation cannot consume or redirect the session.
        TEST_EXPECT(test, !probe.prep.devices().cancel());
        TEST_EXPECT(test, (probe.prep.devices().control(EControl::status, request) == EDeviceOutcome::success));
        TEST_EXPECT(test, probe.prep.devices().cancel());
        until([&]() { return session.status().result_ready; });
        SSessionResult result;
        TEST_EXPECT(test, session.take_result(result) && (result.outcome == ESessionOutcome::success));
        SDeviceResult foreign;
        TEST_EXPECT(test, (probe.prep.devices().take_result(foreign) && (foreign.operation == EControl::status)));
        return;
    }
    if ((scenario <= 68u) || (scenario == 79u))
    {
        const unsigned before = probe.schema_requests;
        TEST_EXPECT(test, session.start(resource, request, 1u) == ESessionOutcome::success);
        if ((scenario == 65u) || (scenario == 68u) || (scenario == 79u))
        {
            until([&]() { return probe.session_posts[0] != 0u; });
        }
        TEST_EXPECT(test, session.stop(true));
        if ((scenario == 67u) || (scenario == 68u))
        {
            probe.prep.close();
            owner.close();
            until([&]() { return !session.pending() && !native.pending(); });
            TEST_EXPECT(test, !session.status().result_ready);
            return;
        }
        until([&]() { return session.status().result_ready; });
        SSessionResult result;
        TEST_EXPECT(test, (session.take_result(result) && (result.outcome == ESessionOutcome::cancelled)));
        TEST_EXPECT(test, !session.take_result(result));
        TEST_EXPECT(test, (probe.schema_requests == before));
        for (unsigned step = 0u; step < 80u; ++step) turn();
        const ESessionOutcome restarted = session.start(resource, request, 1u);
        TEST_EXPECT(test, (restarted == ESessionOutcome::success));
        if (restarted != ESessionOutcome::success) return;
        until([&]() { return session.status().result_ready; });
        TEST_EXPECT(test, (session.take_result(result) && (result.outcome == ESessionOutcome::success) &&
            (result.accepted_presents == 1u) && result.session_cleanup_complete));
        until([&]() { return !session.pending() && !native.pending(); });
        return;
    }

    session_tests::control(1u);
    session_tests::control(2u);
    TEST_EXPECT(test, (session.start(resource, request, 0u) == ESessionOutcome::success));
    until([&]() { return session_tests::presents() == 1u; });
    const bool refresh = (scenario == 71u) || (scenario == 72u);
    const bool retry = (scenario == 70u) || (scenario == 72u);
    if (refresh)
    {
        bridge.change(bridge.context, 11u);
        until([&]() { return SSessionTestAccess::querying(native); });
    }
    if (scenario == 74u) bridge.change(bridge.context, 4u);
    bridge.change(bridge.context, retry ? 8u : 1u);
    const unsigned draws = session_tests::draws(), submits = session_tests::submits();
    for (unsigned step = 0u; step < 160u; ++step) turn();
    TEST_EXPECT(test, (native.native_pending() && SDevicePeerTestAccess::live(owner) && !device_tests::destroyed_devices()));
    TEST_EXPECT(test, (native.next_wake() <= 1000000u));
    if ((scenario == 75u) || (scenario == 76u))
    {
        modules::SExecutionNotification preparation;
        preparation.instance = { 8u };
        preparation.preparation = 189u;
        if (scenario == 75u)
        {
            preparation.first = { 9u };
            probe.owner_event(modules::EExecutionEvent::prepare_shutdown, preparation);
            preparation.first = { 10u };
            probe.worker_event(modules::EExecutionEvent::prepare_shutdown, preparation);
        }
        else
        {
            preparation.first = { 10u };
            probe.worker_event(modules::EExecutionEvent::prepare_shutdown, preparation);
            preparation.first = { 9u };
            probe.owner_event(modules::EExecutionEvent::prepare_shutdown, preparation);
        }
        for (unsigned step = 0u; step < 160u; ++step) turn();
        TEST_EXPECT(test, ((probe.owner_progress.disposition == modules::EPreparationDisposition::pending) &&
            (probe.worker_progress.disposition == modules::EPreparationDisposition::pending) &&
            native.native_pending() && !device_tests::destroyed_devices()));
        session_tests::control(13u);
        until([&]() { return SSessionTestAccess::result(native).graphics_completed == 1u; });
        TEST_EXPECT(test, (native.native_pending() && !SSessionTestAccess::result(native).presentation_released));
        session_tests::control(14u);
        until([&]()
        {
            return (probe.owner_progress.disposition == modules::EPreparationDisposition::complete) &&
                (probe.worker_progress.disposition == modules::EPreparationDisposition::complete);
        });
        SSessionResult discarded;
        TEST_EXPECT(test, (!session.take_result(discarded) && !session.pending() && !native.native_pending() &&
            !session_tests::live() && (probe.owner_markers == 1u) && (probe.worker_markers == 1u)));
        probe.owner_event(modules::EExecutionEvent::stop);
        probe.worker_event(modules::EExecutionEvent::stop);
        TEST_EXPECT(test, (probe.owner_progress.work_complete && probe.worker_progress.work_complete));
        return;
    }
    if ((scenario == 73u) || (scenario == 74u))
    {
        bridge.change(bridge.context, (scenario == 73u) ? 2u : 3u);
        for (unsigned step = 0u; step < 80u; ++step) turn();
        TEST_EXPECT(test, (native.native_pending() && SDevicePeerTestAccess::window(owner).surface() &&
            !device_tests::destroyed_devices()));
    }
    session_tests::control(13u);
    until([&]() { return SSessionTestAccess::result(native).graphics_completed == 1u; });
    // Closing drain schedules one immediate continuation after graphics proof.
    // Let that continuation reach the held presentation poll before inspecting
    // the delayed wake, rather than treating its deliberate immediate work as sleep.
    turn();
    TEST_EXPECT(test, !SSessionTestAccess::result(native).presentation_released);
    TEST_EXPECT(test, (native.next_wake() <= 1000000u));
    session_tests::control(14u);
    until([&]() { return SSessionTestAccess::result(native).presentation_released == 1u; });
    TEST_EXPECT(test, ((session_tests::draws() == draws) && (session_tests::submits() == submits) &&
        (session_tests::presents() == 1u) && native.native_pending()));
    if (retry) bridge.change(bridge.context, 9u);
    if ((scenario != 73u) && (scenario != 74u)) TEST_EXPECT(test, session.stop());
    until([&]() { return session.status().result_ready; });
    SSessionResult result;
    TEST_EXPECT(test, (session.take_result(result) && result.session_cleanup_complete &&
        (result.graphics_completed == 1u) && (result.presentation_released == 1u)));
    until([&]() { return !session.pending() && !native.pending(); });
    if (scenario == 74u)
    {
        until([&]() { return !SDevicePeerTestAccess::window(owner).surface(); });
        bridge.change(bridge.context, 5u);
    }
}

static void session_window_schedule(SProbe& probe, COwnerPeer& owner, const SDeviceWindowBridge& bridge,
    const SDeviceRequest& request, const std::uint64_t resource, const unsigned scenario)
{
    tests::TTestContext& test = probe.test;
    CSessionPrep& session = probe.prep.session();
    unsigned turns{};
    const auto turn = [&]()
    {
        const unsigned calls = session_tests::calls();
        probe.turn();
        // A queued message and service_async are separate bounded invocations.
        TEST_EXPECT(test, ((session_tests::calls() - calls) <= (probe.device_worker ? 8u : 7u)));
        if (!(++turns & 15u)) std::this_thread::sleep_for(std::chrono::milliseconds{ 1 });
    };
    const auto until = [&](const auto& condition)
    {
        for (unsigned step = 0u; !condition() && (step < 6000u); ++step) turn();
        TEST_EXPECT(test, condition());
    };
    const bool held_graphics = (scenario == 7u) || (scenario == 9u) || (scenario == 14u);
    const bool held_present = (scenario == 8u) || (scenario == 9u) || (scenario == 15u);
    if (held_graphics) session_tests::control(1u);
    if (held_present) session_tests::control(2u);
    if (scenario == 23u) session_tests::control(1u);
    if (scenario == 24u) session_tests::control(2u);
    if (scenario == 10u) bridge.change(bridge.context, 1u);
    if (scenario == 12u) session_tests::control(4u);
    if (scenario == 13u) session_tests::control(5u);
    if (scenario == 19u)
    {
        for (unsigned& pressure : probe.session_pressure) pressure = 3u;
    }
    if ((scenario == 5u) || (scenario == 6u)) probe.session_pressure[4] = 100000u;
    if (scenario == 16u) probe.session_pressure[0] = 100000u;
    const std::uint64_t budget = ((scenario == 4u) || (scenario == 5u) || (scenario == 6u) ||
        (scenario == 19u) || (scenario == 21u)) ? 3u : 0u;
    if (scenario == 20u) SSessionTestAccess::limits(test, session, request, resource);
    if ((scenario == 21u) || (scenario == 22u) || ((scenario >= 50u) && (scenario <= 55u))) probe.session_pressure[4] = 100000u;
    TEST_EXPECT(test, (session.start(resource, request, budget) == ESessionOutcome::success));
    TEST_EXPECT(test, (session.start(resource, request, budget) == ESessionOutcome::busy));
    if (((scenario >= 21u) && (scenario <= 24u)) || ((scenario >= 50u) && (scenario <= 55u)))
    {
        if (scenario == 21u) until([&]() { return session.status().result_ready; });
        else if (scenario == 22u) until([&]() { return probe.session_posts[0] != 0u; });
        else until([&]() { return session_tests::presents() != 0u; });
        if (scenario >= 50u)
        {
            SSessionMessage untrusted = SSessionTestAccess::start(session);
            untrusted.descriptor = reinterpret_cast<const void*>(std::uintptr_t{ 1u });
            if (scenario == 54u)
            {
                untrusted.kind = ESessionMessage::result;
                untrusted.descriptor_size = sizeof(SSessionResult);
            }
            const threading::CErasedPodMsg pod = threading::make_pod_message(SSessionTestAccess::slot(session), untrusted);
            modules::SInvocation invocation;
            invocation.event = modules::EExecutionEvent::message;
            invocation.message = &pod;
            const modules::SExecutionNotification link = (scenario == 54u) ? probe.worker_link() : probe.owner_link();
            invocation.source = { connections::SSource::EKind::direct, link.peer, link.first, link.connection };
            if ((scenario == 50u) || (scenario == 54u)) ++invocation.source.endpoint.value;
            if ((scenario == 51u) || (scenario == 55u)) ++invocation.source.connection.value;
            if (scenario == 52u) invocation.source.address = system_ids::executive;
            if (scenario == 53u) invocation.source.kind = connections::SSource::EKind::host;
            const modules::EExecutionStatus rejected = (scenario == 54u) ?
                probe.worker.dispatch(invocation, probe.worker_progress) : probe.device_worker->dispatch(invocation, probe.owner_progress);
            TEST_EXPECT(test, (rejected == modules::EExecutionStatus::failed));
        }
        modules::SExecutionNotification preparation;
        preparation.instance = { 8u };
        preparation.preparation = 89u;
        const bool owner_first = (scenario == 21u) || (scenario == 23u);
        if (owner_first)
        {
            preparation.first = { 9u };
            probe.owner_event(modules::EExecutionEvent::prepare_shutdown, preparation);
            preparation.first = { 10u };
            probe.worker_event(modules::EExecutionEvent::prepare_shutdown, preparation);
        }
        else
        {
            preparation.first = { 10u };
            probe.worker_event(modules::EExecutionEvent::prepare_shutdown, preparation);
            preparation.first = { 9u };
            probe.owner_event(modules::EExecutionEvent::prepare_shutdown, preparation);
        }
        for (unsigned step = 0u; step < 160u; ++step) turn();
        TEST_EXPECT(test, ((probe.owner_progress.disposition == modules::EPreparationDisposition::pending) &&
            (probe.worker_progress.disposition == modules::EPreparationDisposition::pending)));
        TEST_EXPECT(test, !session.status().result_ready);
        if ((scenario == 23u) || (scenario == 24u))
        {
            TEST_EXPECT(test, (session_tests::live() && SDevicePeerTestAccess::session(owner).native_pending() &&
                !device_tests::destroyed_devices()));
        }
        probe.session_pressure[4] = 0u;
        session_tests::control(3u);
        until([&]()
        {
            return (probe.owner_progress.disposition == modules::EPreparationDisposition::complete) &&
                (probe.worker_progress.disposition == modules::EPreparationDisposition::complete);
        });
        TEST_EXPECT(test, (!session.pending() && !session_tests::live() && !owner.pending() && !probe.prep.pending()));
        TEST_EXPECT(test, ((probe.owner_markers == 1u) && (probe.worker_markers == 1u)));
        SSessionResult discarded;
        TEST_EXPECT(test, !session.take_result(discarded));
        probe.owner_event(modules::EExecutionEvent::stop);
        probe.worker_event(modules::EExecutionEvent::stop);
        TEST_EXPECT(test, (probe.owner_progress.work_complete && probe.worker_progress.work_complete));
        return;
    }
    if (scenario == 20u)
    {
        until([&]() { return SDevicePeerTestAccess::session(owner).native_pending(); });
        const SSessionMessage original = SSessionTestAccess::start(session);
        const std::int32_t slot = SSessionTestAccess::slot(session);
        const auto reject = [&](const auto& alter)
        {
            SSessionMessage invalid = original;
            alter(invalid);
            TEST_EXPECT(test, !owner.receive(threading::make_pod_message(slot, invalid), false));
        };
        reject([](SSessionMessage& value) { --value.size; });
        reject([](SSessionMessage& value) { ++value.version; });
        reject([](SSessionMessage& value) { value.kind = static_cast<ESessionMessage>(255u); });
        reject([](SSessionMessage& value) { value.flags = 1u; });
        reject([](SSessionMessage& value) { value.reserved = 1u; });
        reject([](SSessionMessage& value) { value.outcome = 1u; });
        reject([](SSessionMessage& value) { --value.descriptor_size; });
        reject([](SSessionMessage& value) { value.descriptor = nullptr; });
        reject([](SSessionMessage& value) { ++value.instance; value.descriptor = reinterpret_cast<void*>(std::uintptr_t{ 1u }); });
        reject([](SSessionMessage& value) { ++value.device; value.descriptor = reinterpret_cast<void*>(std::uintptr_t{ 1u }); });
        reject([](SSessionMessage& value) { value.session = 0u; });
#if UINTPTR_MAX == UINT32_MAX
        reject([](SSessionMessage& value) { value.pointer_padding = 1u; });
#endif
        TEST_EXPECT(test, !owner.receive(threading::make_pod_message(-1, original), false));
        TEST_EXPECT(test, !owner.receive(threading::make_pod_message(slot, original), true));
        SSessionMessage stop = original;
        stop.kind = ESessionMessage::stop;
        stop.descriptor = nullptr;
        stop.descriptor_size = 0u;
        ++stop.session;
        TEST_EXPECT(test, !owner.receive(threading::make_pod_message(slot, stop), false));
        stop.session = original.session;
        TEST_EXPECT(test, !owner.receive(threading::make_pod_message((slot + 1), stop), false));
        stop.kind = ESessionMessage::result_returned;
        TEST_EXPECT(test, !owner.receive(threading::make_pod_message(slot, stop), false));
        // A second admitted request reserves a separate retained busy terminal,
        // without reading its deliberately inaccessible descriptor.
        SSessionMessage second = original;
        second.session = 1000u;
        second.descriptor = reinterpret_cast<void*>(std::uintptr_t{ 1u });
        TEST_EXPECT(test, owner.receive(threading::make_pod_message(1000, second), false));
        TEST_EXPECT(test, owner.service(probe.owner_communication, { 71u }, false, probe.dependency));
        bool busy_result{};
        for (std::size_t index = 0u; index < probe.replies.size(); ++index)
        {
            SSessionMessage reply;
            if (!probe.replies[index].copy_payload_to(reply) || (reply.session != second.session))
            {
                continue;
            }
            TEST_EXPECT(test, ((reply.kind == ESessionMessage::result) && (reply.outcome == static_cast<std::uint32_t>(ESessionOutcome::busy))));
            TEST_EXPECT(test, !session.receive(probe.replies[index]));
            probe.replies.erase(probe.replies.begin() + index);
            reply.kind = ESessionMessage::result_returned;
            reply.outcome = reply.descriptor_size = 0u;
            reply.descriptor = nullptr;
            TEST_EXPECT(test, !owner.receive(threading::make_pod_message(1001, reply), false));
            TEST_EXPECT(test, owner.receive(threading::make_pod_message(1000, reply), false));
            reply.kind = ESessionMessage::cancel;
            TEST_EXPECT(test, owner.receive(threading::make_pod_message(1000, reply), false));
            TEST_EXPECT(test, !owner.receive(threading::make_pod_message(1001, reply), false));
            busy_result = true;
            break;
        }
        TEST_EXPECT(test, (busy_result && SDevicePeerTestAccess::session(owner).native_pending()));
        TEST_EXPECT(test, session.stop());
        SSessionMessage terminal;
        std::int32_t terminal_slot{ -1 };
        until([&]()
        {
            for (const threading::CErasedPodMsg& pod : probe.replies)
            {
                if (pod.copy_payload_to(terminal) && (terminal.kind == ESessionMessage::result) &&
                    (terminal.session == original.session))
                {
                    terminal_slot = pod.query_async_slot();
                    return true;
                }
            }
            return false;
        });
        const SSessionResult copied = *static_cast<const SSessionResult*>(terminal.descriptor);
        const auto reject_result = [&](const auto& alter)
        {
            SSessionResult invalid = copied;
            alter(invalid);
            SSessionMessage reply = terminal;
            reply.descriptor = &invalid;
            TEST_EXPECT(test, !session.receive(threading::make_pod_message(terminal_slot, reply)));
        };
        reject_result([](SSessionResult& value) { --value.size; });
        reject_result([](SSessionResult& value) { ++value.version; });
        reject_result([](SSessionResult& value) { ++value.instance; });
        reject_result([](SSessionResult& value) { ++value.device; });
        reject_result([](SSessionResult& value) { ++value.session; });
        reject_result([](SSessionResult& value) { ++value.resource; });
        reject_result([](SSessionResult& value) { ++value.binding.surface; });
        reject_result([](SSessionResult& value) { value.reserved = 1u; });
        reject_result([](SSessionResult& value) { value.session_cleanup_complete = 0u; });
        reject_result([](SSessionResult& value) { value.first_failure.operation = static_cast<ESessionCall>(UINT32_MAX); });
        reject_result([](SSessionResult& value) { value.accepted_presents = UINT64_MAX; });
        reject_result([](SSessionResult& value) { value.graphics_completed = UINT64_MAX; });
        reject_result([](SSessionResult& value) { value.presentation_released = UINT64_MAX; });
        alignas(SSessionResult) const std::uint32_t short_prefix[]{ 8u, 1u };
        SSessionMessage short_reply = terminal;
        short_reply.descriptor = short_prefix;
        TEST_EXPECT(test, !session.receive(threading::make_pod_message(terminal_slot, short_reply)));
        TEST_EXPECT(test, !session.receive(threading::make_pod_message((terminal_slot + 1), terminal)));
        ++short_reply.session;
        short_reply.descriptor = reinterpret_cast<void*>(std::uintptr_t{ 1u });
        TEST_EXPECT(test, !session.receive(threading::make_pod_message(terminal_slot, short_reply)));
    }
    if (scenario == 6u)
    {
        // Stop after publication, before its terminal can be copied locally.
        until([&]() { return probe.session_posts[0] != 0u; });
        session.close();
    }
    else if (scenario == 16u)
    {
        until([&]() { return probe.session_pressure[0] < 100000u; });
        TEST_EXPECT(test, session.stop(true));
        TEST_EXPECT(test, !probe.session_posts[0]);
    }
    else if (scenario == 10u)
    {
        until([&]() { return probe.session_posts[0] != 0u; });
        for (unsigned step = 0u; step < 160u; ++step) turn();
        TEST_EXPECT(test, (!session_tests::submits() && !session.status().result_ready));
        bridge.change(bridge.context, 0u);
    }
    else if (scenario == 11u)
    {
        until([&]() { return session_tests::presents() >= 1u; });
        bridge.change(bridge.context, 8u);
        const unsigned before = session_tests::submits();
        for (unsigned step = 0u; step < 160u; ++step) turn();
        TEST_EXPECT(test, (session_tests::submits() == before));
        bridge.change(bridge.context, 9u);
    }
    else if (scenario == 13u)
    {
        // Two same-fingerprint generations, followed by durable pause.
        until([&]() { return SSessionTestAccess::outdated_paused(SDevicePeerTestAccess::session(owner)); });
        for (unsigned step = 0u; step < 160u; ++step) turn();
        const unsigned before = session_tests::calls();
        for (unsigned step = 0u; step < 160u; ++step) turn();
        TEST_EXPECT(test, ((session_tests::calls() == before) && !session_tests::live()));
        const SSessionResult& paused = SSessionTestAccess::result(SDevicePeerTestAccess::session(owner));
        TEST_EXPECT(test, ((paused.rebuilds == 1u) && !paused.acquired && !paused.submitted &&
            !paused.accepted_presents && !paused.presentation_released));
        session_tests::control(7u);
        bridge.change(bridge.context, 0u);
    }
    if (held_graphics || held_present)
    {
        until([&]() { return session_tests::presents() >= 1u; });
        TEST_EXPECT(test, SDevicePeerTestAccess::session(owner).native_pending());
        if ((scenario == 14u) || (scenario == 15u))
        {
            probe.baseline_fixture = probe.captured_platform = true;
            CBaseline& baseline = probe.prep.baseline();
            TEST_EXPECT(test, baseline.configure(CStringView{ "state:/controlled-baseline.bsd" }));
            for (std::uint64_t revision = 1u; revision <= 2u; ++revision)
            {
                if (revision == 2u) controlled_driver_version(23u);
                TEST_EXPECT(test, baseline.check({ revision, {}, EDisplayMode::current }) == EAuditOutcome::success);
                SBaselineResult update;
                TEST_EXPECT(test, finish_baseline(probe, update) && update.adopted && update.cleanup_complete);
                if (revision == 2u) TEST_EXPECT(test, update.comparison.has_changes);
                TEST_EXPECT(test, SDevicePeerTestAccess::session(owner).native_pending() &&
                    (owner.pipelines().current() == resource));
            }
            TEST_EXPECT(test, session.stop());
        }
        else if (scenario == 8u) TEST_EXPECT(test, (probe.prep.pipelines().withdraw(resource) == EPipelineOutcome::success));
        else if (scenario == 9u) bridge.change(bridge.context, 0u);
        else TEST_EXPECT(test, session.stop());
        for (unsigned step = 0u; step < 160u; ++step) turn();
        TEST_EXPECT(test, (SDevicePeerTestAccess::session(owner).native_pending() && session_tests::live()));
        TEST_EXPECT(test, (!session.status().result_ready && !device_tests::destroyed_devices()));
        session_tests::control(3u);
    }
    if ((scenario >= 9u) && (scenario <= 13u))
    {
        until([&]() { return session_tests::presents() >= 3u; });
        TEST_EXPECT(test, session.stop());
    }
    if ((scenario == 17u) || (scenario == 18u))
    {
        until([&]() { return probe.session_posts[0] != 0u; });
        TEST_EXPECT(test, session.stop(scenario == 17u));
    }
    if (scenario == 6u)
    {
        until([&]() { return probe.session_pressure[4] < 100000u; });
        TEST_EXPECT(test, (session.pending() && !session.status().result_ready));
    }
    else
    {
        until([&]() { return session.status().result_ready; });
        TEST_EXPECT(test, (session.start(resource, request, 1u) == ESessionOutcome::busy));
        TEST_EXPECT(test, (!SDevicePeerTestAccess::session(owner).native_pending() && !session_tests::live()));
    }
    if (scenario == 5u)
    {
        session.close();
        TEST_EXPECT(test, (session.pending() && !session.status().result_ready));
    }
    if ((scenario == 5u) || (scenario == 6u))
    {
        // H1B3/P2: no application take_result at either closure order. Busy
        // return keeps both exact conversation obligations alive.
        for (unsigned step = 0u; step < 16u; ++step) turn();
        TEST_EXPECT(test, (session.pending() && SDevicePeerTestAccess::session(owner).pending()));
        probe.session_pressure[4] = 0u;
        until([&]() { return !session.pending(); });
        SSessionResult unavailable;
        TEST_EXPECT(test, !session.take_result(unavailable));
    }
    else
    {
        SSessionResult result;
        TEST_EXPECT(test, (session.take_result(result) && result.session_cleanup_complete));
        const ESessionOutcome expected = ((scenario == 16u) || (scenario == 17u)) ? ESessionOutcome::cancelled :
            ((scenario == 8u) ? ESessionOutcome::invalidated : ESessionOutcome::success);
        TEST_EXPECT(test, (result.outcome == expected));
        if (budget) TEST_EXPECT(test, (result.accepted_presents == budget));
        if (scenario == 12u) TEST_EXPECT(test, (result.rebuilds == 1u));
        if (scenario == 9u) TEST_EXPECT(test, (result.rebuilds == 1u));
        until([&]() { return !session.pending(); });
    }
    if ((scenario == 12u) || (scenario == 13u))
    {
        // Repeat at present instead of acquisition. Out-of-date still
        // enqueues a presentation wait and needs its own release proof.
        CSessionOwner& native = SDevicePeerTestAccess::session(owner);
        until([&]() { return !native.pending(); });
        const bool outdated = scenario == 13u;
        session_tests::control(7u);
        session_tests::control(outdated ? 6u : 16u);
        TEST_EXPECT(test, (session.start(resource, request, 3u) == ESessionOutcome::success));
        if (outdated)
        {
            until([&]() { return SSessionTestAccess::outdated_paused(native); });
            const unsigned calls = session_tests::calls();
            for (unsigned step = 0u; step < 80u; ++step) turn();
            const SSessionResult& paused = SSessionTestAccess::result(native);
            TEST_EXPECT(test, ((session_tests::calls() == calls) && !session_tests::live() &&
                (paused.acquired == 2u) && (paused.submitted == 2u) && !paused.accepted_presents &&
                (paused.graphics_completed == 2u) && (paused.presentation_released == 2u)));
            session_tests::control(7u);
            bridge.change(bridge.context, 12u);
        }
        until([&]() { return session.status().result_ready; });
        SSessionResult fresh;
        const unsigned work = outdated ? 5u : 3u;
        TEST_EXPECT(test, (session.take_result(fresh) && (fresh.outcome == ESessionOutcome::success) &&
            fresh.session_cleanup_complete && (fresh.rebuilds == (outdated ? 2u : 1u)) &&
            (fresh.acquired == work) && (fresh.submitted == work) && (fresh.accepted_presents == 3u) &&
            (fresh.graphics_completed == work) && (fresh.presentation_released == work)));
        until([&]() { return !session.pending() && !native.pending(); });
    }
    if (scenario == 14u)
    {
        TEST_EXPECT(test, (owner.pipelines().current() == resource));
        TEST_EXPECT(test, (session.start(resource, request, 2u) == ESessionOutcome::success));
        until([&]() { return session.status().result_ready; });
        SSessionResult fresh;
        TEST_EXPECT(test, (session.take_result(fresh) && (fresh.outcome == ESessionOutcome::success) &&
            (fresh.accepted_presents == 2u)));
        until([&]() { return !session.pending(); });
    }
}

static void session_boundary_schedule(SProbe& probe, COwnerPeer& owner, const SDeviceWindowBridge& bridge,
    const SDeviceRequest& request, const std::uint64_t resource, const unsigned scenario)
{
    tests::TTestContext& test = probe.test;
    CSessionPrep& session = probe.prep.session();
    CSessionOwner& native = SDevicePeerTestAccess::session(owner);
    const bool capability = (scenario >= 43u) && (scenario <= 49u);
    const auto turn = [&]()
    {
        const unsigned before = session_tests::calls();
        probe.turn();
        TEST_EXPECT(test, ((session_tests::calls() - before) <= (probe.device_worker ? 8u : 7u)));
        std::this_thread::sleep_for(std::chrono::microseconds{ 100 });
    };
    const auto until = [&](const auto& condition)
    {
        for (unsigned step = 0u; !condition() && (step < 6000u); ++step) turn();
        TEST_EXPECT(test, condition());
    };
    const bool wake = (scenario >= 25u) && (scenario <= 29u);
    if ((scenario == 59u) || (scenario == 60u))
    {
        session_tests::control(1u);
        session_tests::control(2u);
        TEST_EXPECT(test, (session.start(resource, request, 0u) == ESessionOutcome::success));
        until([&]() { return session_tests::presents() != 0u; });
        const rendering::SWorkerLink owner_link{ { 71u }, { 9u }, { 10u } };
        const rendering::SWorkerLink prep_link{ { 71u }, { 10u }, { 9u } };
        if (scenario == 59u)
        {
            owner.lost(owner_link);
            probe.prep.lost(prep_link);
        }
        else
        {
            probe.prep.lost(prep_link);
            owner.lost(owner_link);
        }
        TEST_EXPECT(test, (!owner.retired(owner_link) && native.native_pending() && session_tests::live()));
        // Deliver no remote messages after loss: only owned native copies may
        // service cleanup. Exact native completion still precedes pin release.
        for (unsigned step = 0u; step < 40u; ++step)
        {
            bool immediate{};
            TEST_EXPECT(test, owner.service_local(immediate));
        }
        TEST_EXPECT(test, (native.native_pending() && !device_tests::destroyed_devices()));
        session_tests::control(3u);
        for (unsigned step = 0u; native.native_pending() && (step < 4000u); ++step)
        {
            bool immediate{};
            TEST_EXPECT(test, owner.service_local(immediate));
            std::this_thread::sleep_for(std::chrono::microseconds{ 100 });
        }
        TEST_EXPECT(test, (!native.native_pending() && !session_tests::live()));
        TEST_EXPECT(test, (!owner.retired(owner_link) && owner.pipelines().unresolved_children() &&
            pipeline_tests::live_native_children() && !device_tests::destroyed_devices() && vulkan_tests::driver().live));
        std::cout << "Expected retained-parent failure: both peer loss orders drain session native copies; unproved remote pipeline children retain device/instance/backing\n";
        const int result = test.report("VulkanSessionLossRetention");
        std::cout.flush();
        std::cerr.flush();
        std::_Exit(result ? result : 23);
    }
    const unsigned kind = wake ? (scenario - 25u) : 7u;
    if (wake) probe.session_wake_kind = static_cast<int>(kind);
    if ((scenario >= 32u) && (scenario <= 34u))
    {
        for (unsigned& pressure : probe.session_pressure) pressure = 3u;
    }
    const bool finite = (wake && ((kind == 0u) || (kind == 3u) || (kind == 4u))) ||
        (scenario == 43u) || (scenario == 44u) || (scenario == 47u) || (scenario == 48u) || (scenario == 61u);
    const bool closing = (scenario == 39u) || (scenario == 40u);
    if (closing)
    {
        bridge.change(bridge.context, 4u);
        session_tests::control(1u);
        session_tests::control(2u);
    }
    if ((scenario == 41u) || (scenario == 62u))
    {
        session_tests::control(1u);
        session_tests::control(2u);
    }
    const SPipelineDescriptor* held{};
    SPipelineDescriptor immutable;
    if (capability)
    {
        held = owner.pipelines().acquire(resource);
        TEST_EXPECT(test, (held != nullptr));
        if (held) immutable = *held;
        if ((scenario == 43u) || (scenario == 44u)) device_tests::session_capability(1u);
        if (scenario == 45u) device_tests::session_capability(2u);
        if (scenario == 46u) device_tests::session_capability(3u);
        if (scenario == 47u) controlled_session_capability(1u);
        if (scenario == 48u) controlled_session_capability(2u);
        if (scenario == 49u) session_tests::control(12u);
    }
    TEST_EXPECT(test, (session.start(resource, request, finite ? 3u : 0u) == ESessionOutcome::success));
    if ((scenario >= 56u) && (scenario <= 58u))
    {
        probe.session_pressure[0] = 100000u;
        until([&]() { return SSessionTestAccess::ready_to_publish(session); });
        if (scenario == 58u) SSessionTestAccess::exhaust_swapchains(native);
        else
        {
            // Installed surface facts require no further device control or schema work.
            TEST_EXPECT(test, !probe.schema_requests);
            TEST_EXPECT(test, session.stop(true));
        }
        probe.session_pressure[0] = 0u;
        until([&]() { return session.status().result_ready; });
        SSessionResult result;
        TEST_EXPECT(test, (session.take_result(result) && (result.outcome == ((scenario == 58u) ?
            ESessionOutcome::exhausted : ESessionOutcome::cancelled))));
        TEST_EXPECT(test, (!session_tests::calls() && !native.native_pending()));
        until([&]() { return !session.pending() && !native.pending(); });
        return;
    }
    if (capability)
    {
        if (scenario == 43u)
        {
            // Change presentation support in both directions without changing the pixel extent.
            until([&]() { return session_tests::presents() == 1u; });
            TEST_EXPECT(test, session_tests::mapped_queues(1u, 2u));
            device_tests::session_capability(0u);
            bridge.change(bridge.context, 11u);
            until([&]() { return session_tests::presents() == 2u; });
            TEST_EXPECT(test, session_tests::mapped_queues(1u, 1u));
            device_tests::session_capability(1u);
            bridge.change(bridge.context, 11u);
        }
        until([&]() { return session.status().result_ready; });
        SSessionResult result;
        const ESessionOutcome expected = finite ? ESessionOutcome::success : ((scenario == 46u) ?
            ESessionOutcome::needs_prepare : ((scenario == 49u) ? ESessionOutcome::missing_entry : ESessionOutcome::needs_setup));
        TEST_EXPECT(test, (session.take_result(result) && (result.outcome == expected) && result.session_cleanup_complete));
        TEST_EXPECT(test, (held && !std::memcmp(held, &immutable, sizeof(immutable))));
        TEST_EXPECT(test, (device_tests::created_devices() == 1u));
        if (finite)
        {
            TEST_EXPECT(test, (result.graphics_family == 0u) && (result.accepted_presents == 3u));
            if (scenario == 43u) TEST_EXPECT(test, result.rebuilds == 2u);
            if ((scenario == 43u) || (scenario == 44u))
            {
                TEST_EXPECT(test, result.present_family == 1u);
                TEST_EXPECT(test, session_tests::mapped_queues(1u, 2u));
            }
            if (scenario == 44u) TEST_EXPECT(test, !immutable.presentation);
        }
        else TEST_EXPECT(test, (!session_tests::submits() && !session_tests::live()));
        if (scenario == 45u)
        {
            // Same prepared resource, fresh support on every session admission.
            const unsigned dependent = device_tests::dependent_calls();
            for (const ESessionOutcome outcome : { ESessionOutcome::needs_setup, ESessionOutcome::native_failed,
                ESessionOutcome::surface_lost })
            {
                until([&]() { return !session.pending() && !native.pending(); });
                const unsigned before = device_tests::support_calls();
                device_tests::surface_support(k_no_queue, (outcome == ESessionOutcome::native_failed));
                device_tests::lose_surface(outcome == ESessionOutcome::surface_lost);
                TEST_EXPECT(test, session.start(resource, request, 1u) == ESessionOutcome::success);
                until([&]() { return session.status().result_ready; });
                TEST_EXPECT(test, session.take_result(result) && (result.outcome == outcome) && result.session_cleanup_complete);
                TEST_EXPECT(test, (device_tests::support_calls() > before) && (device_tests::dependent_calls() == dependent) &&
                    !session_tests::submits() && !session_tests::live());
            }
            device_tests::lose_surface(false);
        }
        TEST_EXPECT(test, owner.pipelines().release(resource));
        until([&]() { return !session.pending() && !native.pending(); });
        return;
    }
    if (scenario == 35u) until([&]() { return SSessionTestAccess::before_submit(native); });
    else if (scenario == 36u) until([&]() { return probe.session_posts[0] != 0u; });
    else until([&]() { return session_tests::presents() >= 1u; });
    ESessionOutcome expected = ESessionOutcome::success;
    if ((scenario >= 34u) && (scenario <= 36u))
    {
        TEST_EXPECT(test, session.stop(true));
        expected = ESessionOutcome::cancelled;
        TEST_EXPECT(test, owner.pipelines().current() == resource);
    }
    else if (scenario == 61u)
    {
        // Stop invoking RenderPrep entirely while Rendering continues finite
        // frames, native cleanup and retained terminal publication.
        for (unsigned step = 0u; native.native_pending() && (step < 4000u); ++step)
        {
            bool immediate{};
            TEST_EXPECT(test, owner.service_local(immediate));
            TEST_EXPECT(test, owner.service(probe.owner_communication, { 71u }, false, probe.dependency));
            bridge.step(bridge.context, owner, probe.dependency);
            std::this_thread::sleep_for(std::chrono::microseconds{ 100 });
        }
        TEST_EXPECT(test, (!native.native_pending() && !session_tests::live() && (session_tests::presents() == 3u)));
        TEST_EXPECT(test, (native.pending() && !session.status().result_ready && (owner.pipelines().current() == resource)));
        TEST_EXPECT(test, (SDevicePeerTestAccess::live(owner) && !device_tests::destroyed_devices()));
    }
    else if (scenario == 62u)
    {
        bridge.change(bridge.context, 12u);
        bridge.change(bridge.context, 13u);
        bridge.change(bridge.context, 12u);
        for (unsigned step = 0u; step < 80u; ++step) turn();
        TEST_EXPECT(test, (native.native_pending() && (session_tests::presents() == 1u)));
        session_tests::control(13u);
        until([&]() { return SSessionTestAccess::result(native).graphics_completed == 1u; });
        for (unsigned step = 0u; step < 80u; ++step) turn();
        TEST_EXPECT(test, (native.native_pending() && !SSessionTestAccess::result(native).presentation_released &&
            (session_tests::presents() == 1u) && (session_tests::draws() == 1u) && session_tests::live()));
        session_tests::control(14u);
        until([&]() { return session_tests::presents() >= 3u; });
        TEST_EXPECT(test, session.stop());
    }
    else if ((scenario == 41u) || (scenario == 42u))
    {
        if (scenario == 41u)
        {
            SDeviceRequest transition = request;
            transition.device = SSessionTestAccess::start(session).device;
            const std::uint64_t grant = SDevicePeerTestAccess::grant(owner);
            SDeviceRequest refused = transition;
            refused.limits.calls = 1u;
            SDeviceResult failed;
            TEST_EXPECT(test, (probe.prep.devices().control(EControl::transition, refused) == EDeviceOutcome::success));
            TEST_EXPECT(test, (finish_device(probe, failed) && (failed.failure.outcome == EDeviceOutcome::limit) &&
                !failed.old_retired && !SDevicePeerTestAccess::draining(owner) && (SDevicePeerTestAccess::grant(owner) == grant)));
            session_tests::control(3u);
            until([&]() { return session_tests::presents() >= 2u; });
            session_tests::control(2u);
            const unsigned presents = session_tests::presents();
            for (unsigned step = 0u; step < 12u; ++step) turn();
            TEST_EXPECT(test, (probe.prep.devices().control(EControl::transition, transition) == EDeviceOutcome::success));
            until([&]() { return SDevicePeerTestAccess::draining(owner); });
            for (unsigned step = 0u; step < 80u; ++step) turn();
            const SSessionResult& held = SSessionTestAccess::result(native);
            TEST_EXPECT(test, (native.native_pending() && !device_tests::destroyed_devices() &&
                (held.graphics_completed == held.submitted) && (held.presentation_released < held.accepted_presents) &&
                (held.accepted_presents == presents) && !session.status().result_ready));
            session_tests::control(14u);
            expected = ESessionOutcome::closing;
        }
        else
        {
            session_tests::control(11u);
            bridge.change(bridge.context, 0u);
            expected = ESessionOutcome::native_failed;
        }
    }
    else if ((scenario == 37u) || (scenario == 38u))
    {
        const unsigned before = session_tests::presents();
        const CWindowSession& window = SDevicePeerTestAccess::window(owner);
        const platform::windows::SWindowSnapshot initial = window.snapshot();
        if (scenario == 37u) bridge.change(bridge.context, 10u);
        else
        {
            device_tests::zero_surface_extent(true);
            bridge.change(bridge.context, 11u);
            until([&]() { return SSessionTestAccess::refresh_paused(native); });
            const unsigned draws = session_tests::draws(), submits = session_tests::submits();
            for (unsigned step = 0u; step < 160u; ++step) turn();
            TEST_EXPECT(test, (window.snapshot().drawable() && (session_tests::draws() == draws) &&
                (session_tests::submits() == submits) && (session_tests::presents() == before) &&
                (SSessionTestAccess::result(native).graphics_completed == before) &&
                (SSessionTestAccess::result(native).presentation_released == before)));
            const unsigned calls = session_tests::calls();
            for (unsigned step = 0u; step < 80u; ++step) turn();
            TEST_EXPECT(test, ((session_tests::calls() == calls) && (native.next_wake() == UINT64_MAX) &&
                native.uses(resource) && SDevicePeerTestAccess::workload(owner, EPipelineKind::graphics_triangle)));
#if MV_PLATFORM_LINUX
            SSessionTestAccess::sample_wake(test, native);
#endif
            device_tests::zero_surface_extent(false);
            bridge.change(bridge.context, 11u);
        }
        until([&]() { return session_tests::presents() >= (before + 2u); });
        TEST_EXPECT(test, ((window.snapshot().pixel_width == initial.pixel_width) &&
            (window.snapshot().pixel_height == initial.pixel_height) &&
            ((window.binding().revision == initial.presentation_revision) == (scenario == 37u))));
        if (scenario == 38u)
        {
            device_tests::zero_surface_extent(true);
            bridge.change(bridge.context, 11u);
            until([&]() { return SSessionTestAccess::refresh_paused(native); });
        }
        TEST_EXPECT(test, session.stop());
        device_tests::zero_surface_extent(false);
    }
    else if (closing)
    {
        bridge.change(bridge.context, (scenario == 39u) ? 2u : 3u);
        for (unsigned step = 0u; step < 80u; ++step) turn();
        TEST_EXPECT(test, (native.native_pending() && SDevicePeerTestAccess::window(owner).surface() &&
            !device_tests::destroyed_devices()));
        session_tests::control(3u);
        until([&]() { return !native.native_pending() && !SDevicePeerTestAccess::window(owner).surface(); });
        TEST_EXPECT(test, (SDevicePeerTestAccess::live(owner) && !device_tests::destroyed_devices()));
        bridge.change(bridge.context, 5u);
        expected = ESessionOutcome::closing;
    }
    else if (!finite)
    {
        const bool cancel = (kind == 2u) || (scenario == 33u);
        TEST_EXPECT(test, session.stop(cancel));
        if (cancel) expected = ESessionOutcome::cancelled;
    }
    until([&]() { return session.status().result_ready; });
    SSessionResult result;
    TEST_EXPECT(test, (session.take_result(result) && (result.outcome == expected) && result.session_cleanup_complete));
    TEST_EXPECT(test, (((scenario == 36u) || result.swapchain_generation) && !native.native_pending() && !session_tests::live()));
    if ((scenario == 37u) || (scenario == 38u)) TEST_EXPECT(test, !result.rebuilds);
    if (scenario == 62u) TEST_EXPECT(test, ((result.rebuilds == 1u) && (result.extent.width == 1600u) && (result.extent.height == 900u)));
    if (finite) TEST_EXPECT(test, (result.accepted_presents == 3u));
    until([&]() { return !session.pending() && !native.pending(); });
    if (scenario == 41u)
    {
        SDeviceResult transition;
        bool copied{};
        until([&]() { copied |= probe.prep.devices().take_result(transition); return copied; });
        TEST_EXPECT(test, ((transition.failure.outcome == EDeviceOutcome::success) && transition.old_retired));
    }
    if (wake)
    {
        TEST_EXPECT(test, ((probe.session_wake_kind == -1) && (probe.prep_failure_observed || probe.owner_failure_observed)));
        TEST_EXPECT(test, (probe.session_posts[kind] == 1u));
    }
}

void pipeline_window_cases(tests::TTestContext& test, const SDeviceWindowBridge& bridge, const unsigned scenario)
{
    const tests::TMemoryContextScope scope{ test_environment::rendering_memory_context() };
    SProbe probe{ test };
    probe.window_bridge = &bridge;
    probe.pipeline_mode = true;
    probe.session_mode = scenario >= 4u;
    probe.prep.bind(probe.pipeline_domain);
    TEST_EXPECT(test, probe.pipeline_domain.start());
    device_audit_dispatch = controlled_setup();
    if ((scenario == 89u) || (scenario == 90u) || (scenario == 91u)) controlled_compute_atom(64u);
    if ((scenario >= 43u) && (scenario <= 49u)) controlled_session_capability(0u);
    device_creation_dispatch = device_tests::controlled_dispatch(test);
    device_tests::presentation_setup();
    const PFN_vkGetDeviceProcAddr pipeline = pipeline_tests::controlled_native(test);
    const PFN_vkGetDeviceProcAddr graphics = (scenario >= 4u) ?
        session_tests::controlled_native(test, pipeline) : pipeline;
    device_tests::pipeline_dispatch(((scenario == 89u) || (scenario == 90u) || (scenario == 91u)) ?
        compute_tests::peer_native(test, graphics, scenario == 89u) : graphics);
    device_surface_dispatch = bridge.surface;
    vulkan_tests::driver() = {};
    vulkan_tests::driver().khr = true;
    vulkan_tests::driver().supplementary = &device_supplement;
    const SLoader loader = vulkan_tests::loader(native_loader().backend);
    COwnerPeer direct_owner{ loader, probe.owner_communication };
    rendering::SWorkerConfiguration owner_configuration{ { 8u }, thread_ids::rendering };
    modules::SExecutionContext owner_context = probe.context;
    owner_context.endpoint = { 9u };
    owner_context.address = system_ids::ops::make_system_id(module_ids::rendering, thread_ids::rendering);
    owner_context.creation_context = &owner_configuration;
    owner_context.communication = &probe.owner_communication;
    TDeviceWorker owner_worker{ owner_context };
    const bool workers = ((scenario >= 21u) && (scenario <= 24u)) || ((scenario >= 50u) && (scenario <= 55u)) ||
        (scenario == 75u) || (scenario == 76u) || ((scenario >= 82u) && (scenario <= 88u));
    COwnerPeer& owner = workers ? owner_worker.peer_work() : direct_owner;
    probe.device_owner = &owner;
    if (workers)
    {
        probe.device_worker = &owner_worker;
        probe.start_worker();
        probe.owner_event(modules::EExecutionEvent::start);
        modules::SExecutionNotification participation;
        participation.correlation = 0;
        participation.connection_status = connections::EStatus::success;
        probe.owner_event(modules::EExecutionEvent::participation, participation);
        probe.owner_event(modules::EExecutionEvent::connection_offered, probe.owner_link());
        probe.owner_event(modules::EExecutionEvent::connection_available, probe.owner_link());
        TEST_EXPECT(test, probe.owner_progress.ready);
    }
    else owner.activate({ { 71u }, { 9u }, { 10u } });
    TEST_EXPECT(test, owner.begin(EControl::ensure, 0u, { EProfile::presentation, EDiagnostics::off }) == EOutcome::success);
    SMessage instance;
    for (unsigned turn = 0u; !instance.generation && (turn < 40u); ++turn)
    {
        bool continuation{};
        TEST_EXPECT(test, owner.service_local(continuation));
        (void)owner.take_result(instance);
    }
    SDeviceRequest request;
    request.instance = instance.generation;
    // Ordinary window close must preserve a healthy device even without compute use.
    request.purposes = k_purpose_mask;
    TEST_EXPECT(test, probe.prep.devices().control(EControl::ensure, request) == EDeviceOutcome::success);
    SDeviceResult device;
    TEST_EXPECT(test, finish_device(probe, device));
    TEST_EXPECT(test, device.failure.outcome == EDeviceOutcome::success);
    const CWindowSession& window = SDevicePeerTestAccess::window(owner);
    if (scenario == 0u)
    {
        bridge.change(bridge.context, 1u);
        for (unsigned turn = 0u; turn < 8u; ++turn) probe.turn();
        TEST_EXPECT(test, window.ready() && (window.snapshot().visibility == platform::windows::EVisibility::minimised) &&
            window.snapshot().pixel_width && !window.snapshot().drawable());
    }
    const auto prepare = [&](const std::uint64_t correlation)
    {
        CBakedDocumentBlock sources;
        bundle::CBundleView view;
        shader::CCompileRequest compile;
        TEST_EXPECT(test, pipeline_tests::inputs(sources, view, compile));
        SDeviceRequest preparation = request;
        if (scenario == 44u) preparation.purposes = k_purpose_graphics | k_purpose_compute;
        return probe.prep.pipelines().prepare(correlation, preparation, std::move(sources));
    };
    const auto finish = [&](SPipelineResult& result)
    {
        for (unsigned turn = 0u; turn < 1600u; ++turn)
        {
            probe.turn();
            if (probe.prep.pipelines().take_result(result))
            {
                return true;
            }
        }
        return false;
    };
    TEST_EXPECT(test, prepare(1u) == EPipelineOutcome::success);
    if ((scenario == 1u) || (scenario == 2u))
    {
        for (unsigned turn = 0u; !probe.prep.pipelines().status().exposed && (turn < 1600u); ++turn) probe.turn();
        threading::CErasedPodMsg held;
        SPipelineMessage offered;
        for (std::size_t index = 0u; index < probe.pods.size(); ++index)
        {
            if (probe.pods[index].copy_payload_to(offered) && (offered.kind == EPipelineMessage::offer))
            {
                held = probe.pods[index];
                probe.pods.erase(probe.pods.begin() + index);
                break;
            }
        }
        TEST_EXPECT(test, offered.descriptor != nullptr);
        if (!offered.descriptor) return;
        const SSurfaceBinding cached = window.binding();
        TEST_EXPECT(test, ((cached.provider == offered.descriptor->surface.provider) && (cached.window == offered.descriptor->surface.window) &&
            (cached.surface == offered.descriptor->surface.surface) && (cached.revision == offered.descriptor->surface.revision)));
        if (scenario == 1u) bridge.change(bridge.context, 8u);
        else SDevicePeerTestAccess::close_window(owner);
        TEST_EXPECT(test, (SDevicePeerTestAccess::live(owner) && !device_tests::destroyed_devices()));
        TEST_EXPECT(test, window.binding().revision == cached.revision);
        TEST_EXPECT(test, owner.receive(held, false));
        TEST_EXPECT(test, !owner.pipelines().current() && !owner.pipelines().acquire(offered.identity));
        if (scenario == 1u) bridge.change(bridge.context, 9u);
    }
    SPipelineResult result;
    TEST_EXPECT(test, finish(result));
    const bool accepted = (scenario == 0u) || (scenario >= 3u);
    TEST_EXPECT(test, ((result.outcome == (accepted ? EPipelineOutcome::success : EPipelineOutcome::rejected)) &&
        (result.accepted == accepted) && result.created));
    if (scenario == 3u)
    {
        const SPipelineDescriptor* const original = owner.pipelines().acquire(result.resource);
        TEST_EXPECT(test, original != nullptr);
        TEST_EXPECT(test, !probe.schema_requests);
        TEST_EXPECT(test, probe.prep.pipelines().withdraw(result.resource) == EPipelineOutcome::success);
        for (unsigned turn = 0u; turn < 20u; ++turn) probe.turn();
        TEST_EXPECT(test, original && original->objects.pipeline && (pipeline_tests::live_native_children() == 3u));
        TEST_EXPECT(test, owner.pipelines().release(result.resource));
        for (unsigned turn = 0u; turn < 40u; ++turn) probe.turn();
        TEST_EXPECT(test, !pipeline_tests::live_native_children());
        TEST_EXPECT(test, (prepare(2u) == EPipelineOutcome::success));
        SPipelineResult fresh;
        TEST_EXPECT(test, finish(fresh));
        TEST_EXPECT(test, fresh.accepted && (fresh.resource != result.resource));
    }
    if (scenario == 89u)
    {
        SDeviceRequest compute_request = request;
        compute_request.purposes = k_purpose_compute;
        compute_request.device = device.generation;
        CBakedDocumentBlock backing;
        bundle::CBundleView sources;
        shader::CCompileRequest compilation;
        TEST_EXPECT(test, pipeline_tests::compute_inputs(backing, sources, compilation));
        TEST_EXPECT(test, probe.prep.pipelines().prepare(2u, compute_request, std::move(backing),
            EPipelineKind::compute_u32) == EPipelineOutcome::success);
        SPipelineResult compute_pipeline;
        TEST_EXPECT(test, finish(compute_pipeline));
        TEST_EXPECT(test, compute_pipeline.accepted &&
            (compute_pipeline.kind == EPipelineKind::compute_u32) &&
            (compute_pipeline.outcome == EPipelineOutcome::success) &&
            (compute_pipeline.resource != result.resource) &&
            (probe.prep.pipelines().status().occupied == 2u) &&
            (compute_tests::peer_live() == 3u));
        CSessionPrep& session = probe.prep.session();
        CSessionOwner& native = SDevicePeerTestAccess::session(owner);
        session_tests::control(1u);
        TEST_EXPECT(test, session.start(result.resource, request, 0u) == ESessionOutcome::success);
        for (unsigned turn = 0u; !session_tests::presents() && (turn < 6000u); ++turn) probe.turn();
        TEST_EXPECT(test, session_tests::presents() && native.native_pending() &&
            SDevicePeerTestAccess::workload(owner, EPipelineKind::graphics_triangle) &&
            !compute_tests::peer_submits());
        TEST_EXPECT(test, probe.prep.compute().start(compute_pipeline.resource, compute_request) ==
            EComputeOutcome::busy);
        const auto rejected_compute = [&](const std::int32_t slot, const std::uint64_t operation)
        {
            SComputeMessage start;
            start.kind = EComputeMessage::start;
            start.instance = request.instance;
            start.device = device.generation;
            start.operation = operation;
            start.descriptor = reinterpret_cast<const void*>(std::uintptr_t{ 1u });
            start.descriptor_size = sizeof(SComputeStart);
            TEST_EXPECT(test, owner.receive(threading::make_pod_message(slot, start), false));
            const std::size_t before = probe.replies.size();
            TEST_EXPECT(test, SDevicePeerTestAccess::compute(owner).service(
                probe.owner_communication, { 71u }));
            TEST_EXPECT(test, probe.replies.size() == (before + 1u));
            if (probe.replies.size() > before)
            {
                SComputeMessage reply;
                TEST_EXPECT(test, probe.replies.back().copy_payload_to(reply) &&
                    (probe.replies.back().query_async_slot() == slot) &&
                    (reply.kind == EComputeMessage::result) &&
                    (reply.outcome == static_cast<std::uint32_t>(EComputeOutcome::busy)));
                const SComputeExecutionResult* const terminal =
                    static_cast<const SComputeExecutionResult*>(reply.descriptor);
                TEST_EXPECT(test, terminal && terminal->valid() &&
                    (terminal->outcome == EComputeOutcome::busy) &&
                    !terminal->submissions && !terminal->completions &&
                    terminal->buffer_use_quiescent && terminal->execution_cleanup_complete);
                probe.replies.pop_back();
                start.kind = EComputeMessage::result_returned;
                start.descriptor = nullptr;
                start.descriptor_size = 0u;
                TEST_EXPECT(test, owner.receive(threading::make_pod_message(slot, start), false));
            }
        };
        rejected_compute(100, 1u);
        TEST_EXPECT(test, SDevicePeerTestAccess::workload(owner, EPipelineKind::graphics_triangle) &&
            !compute_tests::peer_submits());
        session_tests::control(3u);
        bridge.change(bridge.context, 8u);
        for (unsigned turn = 0u; turn < 160u; ++turn) probe.turn();
        const unsigned before = session_tests::submits();
        for (unsigned turn = 0u; turn < 160u; ++turn) probe.turn();
        // The paused session can retain an idle swapchain scope; no additional
        // frame submission and the device reservation are the relevant facts.
        TEST_EXPECT(test, session.pending());
        TEST_EXPECT(test, SDevicePeerTestAccess::workload(owner, EPipelineKind::graphics_triangle));
        TEST_EXPECT(test, session_tests::submits() == before);
        TEST_EXPECT(test, !compute_tests::peer_submits());
        rejected_compute(101, 2u);
        TEST_EXPECT(test, session.stop());
        bridge.change(bridge.context, 9u);
        SSessionResult stopped;
        bool terminal{};
        for (unsigned turn = 0u; !terminal && (turn < 6000u); ++turn)
        {
            probe.turn();
            terminal = session.take_result(stopped);
        }
        TEST_EXPECT(test, terminal && (stopped.outcome == ESessionOutcome::success) &&
            stopped.session_cleanup_complete && !native.native_pending() &&
            !SDevicePeerTestAccess::workload(owner, EPipelineKind::graphics_triangle) &&
            !compute_tests::peer_submits());
    }
    else if ((scenario == 90u) || (scenario == 91u))
    {
        SDeviceRequest compute_request = request;
        compute_request.purposes = k_purpose_compute;
        compute_request.device = device.generation;
        CBakedDocumentBlock backing;
        bundle::CBundleView sources;
        shader::CCompileRequest compilation;
        TEST_EXPECT(test, pipeline_tests::compute_inputs(backing, sources, compilation));
        TEST_EXPECT(test, probe.prep.pipelines().prepare(2u, compute_request, std::move(backing),
            EPipelineKind::compute_u32) == EPipelineOutcome::success);
        SPipelineResult compute_pipeline;
        TEST_EXPECT(test, finish(compute_pipeline));
        TEST_EXPECT(test, compute_pipeline.accepted &&
            (compute_pipeline.outcome == EPipelineOutcome::success) &&
            (probe.prep.pipelines().status().occupied == 2u));
        compute_tests::peer_hold(true);
        TEST_EXPECT(test, probe.prep.compute().start(compute_pipeline.resource, compute_request) ==
            EComputeOutcome::success);
        for (unsigned turn = 0u;
            !SDevicePeerTestAccess::workload(owner, EPipelineKind::compute_u32) &&
            (turn < 5000u); ++turn) probe.turn();
        TEST_EXPECT(test, SDevicePeerTestAccess::workload(owner, EPipelineKind::compute_u32) &&
            !compute_tests::peer_submits() && !session_tests::submits());
        TEST_EXPECT(test, probe.prep.session().start(result.resource, request, 1u) ==
            ESessionOutcome::busy);
        for (unsigned turn = 0u; (compute_tests::peer_submits() < 1u) && (turn < 5000u); ++turn)
            probe.turn();
        TEST_EXPECT(test, (compute_tests::peer_submits() == 1u) &&
            SDevicePeerTestAccess::compute(owner).native_pending() &&
            SDevicePeerTestAccess::workload(owner, EPipelineKind::compute_u32) &&
            !session_tests::submits());
        if (scenario == 91u)
        {
            bridge.change(bridge.context, 2u);
            for (unsigned turn = 0u; window.pending() && (turn < 2000u); ++turn) probe.turn();
            TEST_EXPECT(test, !window.pending() && !window.surface() &&
                SDevicePeerTestAccess::live(owner) && !device_tests::destroyed_devices() &&
                SDevicePeerTestAccess::compute(owner).native_pending() &&
                SDevicePeerTestAccess::workload(owner, EPipelineKind::compute_u32) &&
                (compute_tests::peer_submits() == 1u) && !session_tests::submits());
        }
        else
        {
            TEST_EXPECT(test, probe.prep.session().start(result.resource, request, 1u) ==
                ESessionOutcome::busy);
        }
        compute_tests::peer_hold(false);
        SComputeReport compute_result;
        bool verified{};
        for (unsigned turn = 0u; !verified && (turn < 5000u); ++turn)
        {
            probe.turn();
            verified = probe.prep.compute().take_result(compute_result);
        }
        TEST_EXPECT(test, verified && (compute_result.outcome == EComputeOutcome::success) &&
            (compute_result.execution.submissions == 1u) &&
            (compute_result.execution.completions == 1u) &&
            (compute_result.checked == 256u) && !compute_result.mismatches &&
            compute_result.values_valid && compute_result.buffer_returned &&
            compute_result.cleanup_complete);
        for (std::uint32_t i = 0u; verified && (i < 256u); ++i)
            TEST_EXPECT(test, compute_result.values[i] == (3u * i) + 7u);
        for (unsigned turn = 0u; (probe.prep.compute().pending() ||
            SDevicePeerTestAccess::compute(owner).pending()) && (turn < 80u); ++turn) probe.turn();
        TEST_EXPECT(test, !probe.prep.compute().pending() &&
            !SDevicePeerTestAccess::compute(owner).pending() &&
            !SDevicePeerTestAccess::workload(owner, EPipelineKind::compute_u32));
        if (scenario == 90u)
        {
            compute_tests::peer_graphics_calls(true);
            CSessionPrep& session = probe.prep.session();
            TEST_EXPECT(test, session.start(result.resource, request, 1u) == ESessionOutcome::success);
            SSessionResult graphics_result;
            bool complete{};
            for (unsigned turn = 0u; !complete && (turn < 6000u); ++turn)
            {
                probe.turn();
                complete = session.take_result(graphics_result);
            }
            TEST_EXPECT(test, complete && (graphics_result.outcome == ESessionOutcome::success) &&
                (graphics_result.accepted_presents == 1u) &&
                graphics_result.session_cleanup_complete &&
                !SDevicePeerTestAccess::workload(owner, EPipelineKind::graphics_triangle) &&
                (session_tests::submits() == 1u) && (compute_tests::peer_submits() == 1u));
        }
    }
    else if (scenario == 77u)
    {
        CSessionPrep& session = probe.prep.session();
        CSessionOwner& native = SDevicePeerTestAccess::session(owner);
        const auto terminal = [&](SSessionResult& value)
        {
            bool copied{};
            for (unsigned step = 0u; (!copied || session.pending() || native.pending()) && (step < 6000u); ++step)
            {
                probe.turn();
                if (!copied) copied = session.take_result(value);
                if (!(step & 15u)) std::this_thread::sleep_for(std::chrono::milliseconds{ 1 });
            }
            TEST_EXPECT(test, (copied && !session.pending() && !native.pending()));
        };
        TEST_EXPECT(test, (session.start(result.resource, request, 1u) == ESessionOutcome::success));
        SSessionResult first;
        terminal(first);
        TEST_EXPECT(test, (first.outcome == ESessionOutcome::success));
        const SSessionMessage old_tuple = SSessionTestAccess::start(session);
        const std::int32_t old_slot = SSessionTestAccess::slot(session);
        TEST_EXPECT(test, !probe.schema_requests);
        SSessionMessage replay = old_tuple;
        replay.kind = ESessionMessage::result;
        replay.descriptor = &first;
        replay.descriptor_size = sizeof(first);
        TEST_EXPECT(test, !session.receive(threading::make_pod_message(old_slot, replay)));
        replay = old_tuple;
        ++replay.device;
        replay.descriptor = reinterpret_cast<void*>(std::uintptr_t{ 1u });
        TEST_EXPECT(test, !owner.receive(threading::make_pod_message((old_slot + 1), replay), false));
        TEST_EXPECT(test, session.start(result.resource, request, 1u) == ESessionOutcome::success);
        for (unsigned step = 0u; !native.native_pending() && (step < 2000u); ++step) probe.turn();
        TEST_EXPECT(test, native.native_pending());
        SSessionResult restarted;
        terminal(restarted);
        TEST_EXPECT(test, ((restarted.outcome == ESessionOutcome::success) &&
            (restarted.accepted_presents == 1u)));
    }
    else if ((scenario >= 63u) && (scenario != 89u) && (scenario != 90u) && (scenario != 91u))
        session_review_schedule(probe, owner, bridge, request, result.resource, scenario);
    else if ((scenario >= 25u) && !workers) session_boundary_schedule(probe, owner, bridge, request, result.resource, scenario);
    else if (scenario >= 4u) session_window_schedule(probe, owner, bridge, request, result.resource, scenario);
    probe.prep.close();
    owner.close();
    for (unsigned turn = 0u; (owner.pending() || probe.prep.pending() || !probe.pods.empty() || !probe.replies.empty()) && (turn < 2000u); ++turn) probe.turn();
    TEST_EXPECT(test, (!owner.pending() && !probe.prep.pending() && !window.pending() && !vulkan_tests::driver().live));
    TEST_EXPECT(test, !pipeline_tests::live_native_children() &&
        (((scenario != 89u) && (scenario != 90u) && (scenario != 91u)) || !compute_tests::peer_live()) &&
        (device_tests::created_devices() == device_tests::destroyed_devices()));
    device_surface_dispatch = nullptr;
}

static void collect_cancelled_stage(SProbe& probe, memory::CMemoryContext& context)
{
    tests::TTestContext& test = probe.test;
    CPipelinePrep& pipelines = probe.prep.pipelines();
    threading::transports::TAcquiredArenaSlot<threading::SBatchWork, threading::k_batch_channel_capacity> item(
        probe.batch_shared.work);
    TEST_EXPECT(test, static_cast<bool>(item));
    if (!item) return;
    const threading::SBatchWork work = *item;
    TEST_EXPECT(test, item.recycle());
    TEST_EXPECT(test, work.object && (work.object == SPipelineTestAccess::stage(pipelines)));
    work.function(work.object);
    TEST_EXPECT(test, work.requester->complete({ work.correlation, threading::EBatchCompletion::executed }));
    TEST_EXPECT(test, pipelines.reading() && (SPipelineTestAccess::stage(pipelines) == work.object));

    // Only the next stage's backing should inherit this collection context.
    const tests::TMemoryContextScope scope{ &context };
    bool continuation{};
    TEST_EXPECT(test, probe.pipeline_domain.service(continuation));
    TEST_EXPECT(test, !pipelines.reading() && !SPipelineTestAccess::stage(pipelines));
}

void pipeline_peer_cases(tests::TTestContext& test, const char* const scenario)
{
    tests::TAllocationFailureFixture requests;
    memory::CMemoryAllocator allocator{ &requests, &tests::allocate_with_failure, &tests::deallocate_test_memory };
    memory::CMemoryContext stage_context{ allocator };
    SProbe probe{ test };
    const bool missing_compiler = std::strcmp(scenario, "pipeline-peer-no-compiler") == 0;
    const bool terminals = std::strcmp(scenario, "pipeline-peer-terminals") == 0;
    const bool compute_batch_replacement = std::strcmp(scenario, "pipeline-peer-compute-batch-replacement") == 0;
    const bool compute_offer_replacement = std::strcmp(scenario, "pipeline-peer-compute-offer-replacement") == 0;
    const bool compute_replacement = compute_batch_replacement || compute_offer_replacement;
    const bool offer_replacement = (std::strcmp(scenario, "pipeline-peer-offer-replacement") == 0) ||
        compute_offer_replacement;
    const bool replacement_case = (std::strcmp(scenario, "pipeline-peer-queued-replacement") == 0) ||
        offer_replacement || compute_batch_replacement;
    const bool ineligible = (std::strncmp(scenario, "pipeline-peer-ineligible-", 25u) == 0) && (std::strlen(scenario) == 26u);
    const bool child_cancel = std::strcmp(scenario, "pipeline-peer-child-cancel") == 0;
    const bool close_local = std::strcmp(scenario, "pipeline-peer-close-local") == 0;
    const bool close_inflight = std::strcmp(scenario, "pipeline-peer-close-inflight") == 0;
    const bool access_cancel = std::strcmp(scenario, "pipeline-peer-access-cancel") == 0;
    const bool coexist = std::strcmp(scenario, "pipeline-peer-coexist") == 0;
    const bool capability_reuse = std::strcmp(scenario, "pipeline-peer-capability-reuse") == 0;
    const bool wake_case = (std::strncmp(scenario, "pipeline-peer-wake-", 19u) == 0) &&
        (std::strlen(scenario) == 20u) && (scenario[19] >= '0') && (scenario[19] <= '4');
    const bool rejected_wake = std::strcmp(scenario, "pipeline-peer-wake-2") == 0;
    const bool reject_case = rejected_wake || ((std::strncmp(scenario, "pipeline-peer-reject-", 21u) == 0) &&
        (std::strlen(scenario) == 22u) && (scenario[21] >= '0') && (scenario[21] <= '2'));
    const bool baseline_case = (std::strncmp(scenario, "pipeline-peer-baseline-", 23u) == 0) &&
        (std::strlen(scenario) == 24u) && (scenario[23] >= '0') && (scenario[23] <= '4');
    const bool owner_first = std::strcmp(scenario, "pipeline-peer-held-owner-first") == 0;
    const bool prep_first = std::strcmp(scenario, "pipeline-peer-held-prep-first") == 0;
    const bool worker_loss = std::strcmp(scenario, "pipeline-peer-worker-loss") == 0;
    const bool workers = owner_first || prep_first || worker_loss;
    const bool queued = (std::strcmp(scenario, "pipeline-peer-queued") == 0) || terminals || workers || replacement_case || coexist;
    const bool pressure = std::strcmp(scenario, "pipeline-peer-pressure") == 0;
    const bool cancellation = std::strcmp(scenario, "pipeline-peer-cancel") == 0;
    const bool basic = std::strcmp(scenario, "pipeline-peer") == 0;
    const bool known = basic || terminals || replacement_case || cancellation ||
        (ineligible && (scenario[25] >= '1') && (scenario[25] <= '4')) || child_cancel || coexist || reject_case ||
        wake_case || baseline_case || workers || queued || pressure || capability_reuse || access_cancel ||
        close_local || close_inflight || missing_compiler;
    TEST_EXPECT(test, known);
    if (!known) return;
    probe.batch_shared.runner_count = queued ? 1u : 0u;
    if (wake_case)
    {
        probe.pipeline_wake_kind = std::atoi(scenario + 19u);
        TEST_EXPECT(test, (probe.pipeline_wake_kind >= 0) && (probe.pipeline_wake_kind <= 4));
    }
    if (pressure)
    {
        for (unsigned& count : probe.pipeline_pressure) count = 3u;
    }
    probe.pipeline_mode = true;
    probe.prep.bind(probe.pipeline_domain);
    TEST_EXPECT(test, probe.pipeline_domain.start());
    device_audit_dispatch = controlled_setup();
    if (compute_replacement) controlled_compute_atom(64u);
    device_creation_dispatch = device_tests::controlled_dispatch(test);
    const PFN_vkGetDeviceProcAddr pipeline_dispatch = pipeline_tests::controlled_native(test);
    device_tests::pipeline_dispatch(compute_replacement ?
        compute_tests::peer_native(test, pipeline_dispatch) :
        pipeline_dispatch);
    vulkan_tests::driver() = {};
    vulkan_tests::driver().supplementary = &device_supplement;
    const SLoader loader = vulkan_tests::loader();
    COwnerPeer direct_owner{ loader, probe.owner_communication };
    rendering::SWorkerConfiguration owner_configuration{ { 8u }, thread_ids::rendering };
    modules::SExecutionContext owner_context = probe.context;
    owner_context.endpoint = { 9u };
    owner_context.address = system_ids::ops::make_system_id(module_ids::rendering, thread_ids::rendering);
    owner_context.creation_context = &owner_configuration;
    owner_context.communication = &probe.owner_communication;
    TDeviceWorker owner_worker{ owner_context };
    COwnerPeer& owner = workers ? owner_worker.peer_work() : direct_owner;
    probe.device_owner = &owner;
    if (workers)
    {
        probe.device_worker = &owner_worker;
        probe.start_worker();
        probe.owner_event(modules::EExecutionEvent::start);
        modules::SExecutionNotification participation;
        participation.correlation = 0;
        participation.connection_status = connections::EStatus::success;
        probe.owner_event(modules::EExecutionEvent::participation, participation);
        probe.owner_event(modules::EExecutionEvent::connection_offered, probe.owner_link());
        probe.owner_event(modules::EExecutionEvent::connection_available, probe.owner_link());
        TEST_EXPECT(test, probe.owner_progress.ready);
    }
    else owner.activate({ { 71u }, { 9u }, { 10u } });
    TEST_EXPECT(test, owner.begin(EControl::ensure, 0u, {}) == EOutcome::success);
    SMessage instance;
    for (unsigned turn = 0u; (turn < 40u) && !instance.generation; ++turn)
    {
        bool continuation{};
        TEST_EXPECT(test, owner.service_local(continuation));
        (void)owner.take_result(instance);
    }
    TEST_EXPECT(test, ((instance.outcome == EOutcome::success) && (instance.generation == 1u)));
    SDeviceRequest request;
    request.instance = instance.generation;
    request.purposes = compute_replacement ? k_purpose_compute : k_purpose_graphics;
    SDeviceAccess creation_access;
    if (capability_reuse)
    {
        SDeviceRequest compute = request;
        compute.purposes = k_purpose_compute;
        TEST_EXPECT(test, probe.prep.devices().control(EControl::ensure, compute) == EDeviceOutcome::success);
        SDeviceResult created;
        TEST_EXPECT(test, finish_device(probe, created));
        TEST_EXPECT(test, (created.failure.outcome == EDeviceOutcome::success) && (created.generation == 1u));
        TEST_EXPECT(test, probe.prep.devices().request_access(instance.generation, created.generation) == EDeviceOutcome::success);
        bool acquired{};
        for (unsigned turn = 0u; !acquired && (turn < 1600u); ++turn)
        {
            probe.turn();
            acquired = probe.prep.devices().query(&copy_device_access, &creation_access);
        }
        TEST_EXPECT(test, acquired && (creation_access.enabled.purposes == k_purpose_compute));
    }
    if (ineligible) controlled_pipeline_requirement(static_cast<unsigned>(scenario[25] - '0'));
    const auto prepare = [&](const std::uint64_t correlation)
    {
        CBakedDocumentBlock source;
        bundle::CBundleView view;
        shader::CCompileRequest compile;
        TEST_EXPECT(test, compute_replacement ?
            pipeline_tests::compute_inputs(source, view, compile) :
            pipeline_tests::inputs(source, view, compile));
        return probe.prep.pipelines().prepare(correlation, request, std::move(source),
            compute_replacement ? EPipelineKind::compute_u32 : EPipelineKind::graphics_triangle);
    };
    const auto finish = [&](SPipelineResult& result)
    {
        for (unsigned turn = 0u; turn < 1600u; ++turn)
        {
            probe.turn();
            if (probe.prep.pipelines().take_result(result))
            {
                return true;
            }
        }
        return false;
    };
    CPipelinePrep& pipelines = probe.prep.pipelines();
    const auto check_candidate = [&](const std::uint64_t resource)
    {
        TEST_EXPECT(test, resource && pipelines.status().operation_pending);
        TEST_EXPECT(test, pipelines.withdraw(resource) == EPipelineOutcome::not_pending);
        TEST_EXPECT(test, !pipelines.status().closing);
    };
    const auto check_late_cancel = [&](const EPipelineMessage reply, const std::uint64_t correlation)
    {
        // Deliver the first reply of this kind without the local progress step that normally follows it.
        const unsigned kind = static_cast<unsigned>(reply);
        for (unsigned turn = 0u; !probe.pipeline_posts[kind] && (turn < 1600u); ++turn) probe.turn();
        TEST_EXPECT(test, (probe.pipeline_posts[kind] == 1u) && (probe.replies.size() == 1u));
        if (probe.replies.empty()) return;
        TEST_EXPECT(test, probe.prep.receive(probe.replies.front(), false));
        probe.replies.erase(probe.replies.begin());
        TEST_EXPECT(test, SPipelineTestAccess::finishing(pipelines) && !pipelines.status().result_ready);
        TEST_EXPECT(test, !pipelines.cancel(correlation));
        probe.turn();
        TEST_EXPECT(test, pipelines.status().result_ready && !pipelines.cancel(correlation));
        TEST_EXPECT(test, !probe.pipeline_posts[static_cast<unsigned>(EPipelineMessage::withdraw)]);
    };
    CBakedDocumentBlock shader_backing;
    image::texture::CEncodedTexture texture_backing;
    probe.pipeline_coexist = probe.pipeline_hold_batch = coexist;
    probe.device_grant_busy = access_cancel;
    TEST_EXPECT(test, prepare(1u) == EPipelineOutcome::success);
    TEST_EXPECT(test, prepare(2u) == EPipelineOutcome::busy);
    if (close_local || close_inflight)
    {
        // Ordinary peer shutdown, with no fixture consuming the ensure result.
        const auto reached = [&]()
        {
            return close_local ? SDevicePeerTestAccess::discovering(probe.prep.devices()) :
                SDevicePeerTestAccess::waiting(probe.prep.devices());
        };
        for (unsigned turn = 0u; !reached() && (turn < 1600u); ++turn) probe.turn();
        TEST_EXPECT(test, reached() && SPipelineTestAccess::ensuring(probe.prep.pipelines()));
        if (close_inflight)
        {
            probe.turn();
            TEST_EXPECT(test, SDevicePeerTestAccess::waiting(probe.prep.devices()));
        }
        probe.prep.close();
        owner.close();
        for (unsigned turn = 0u; turn < 100u; ++turn) probe.turn();
        TEST_EXPECT(test, SPipelineTestAccess::received_cancel(probe.prep.pipelines()));
        TEST_EXPECT(test, !probe.prep.pending() && !owner.pending() && !vulkan_tests::driver().live &&
            !pipeline_tests::native_calls() && (device_tests::destroyed_devices() == device_tests::created_devices()));
        return;
    }
    if (access_cancel)
    {
        for (unsigned turn = 0u; !SDevicePeerTestAccess::awaiting_grant(probe.prep.devices()) && (turn < 1600u); ++turn)
        {
            probe.turn();
        }
        TEST_EXPECT(test, SDevicePeerTestAccess::awaiting_grant(probe.prep.devices()));
        check_candidate(pipelines.status().resources[0]);
        TEST_EXPECT(test, probe.prep.pipelines().cancel(1u));
        for (unsigned turn = 0u; turn < 12u; ++turn) probe.turn();
        TEST_EXPECT(test, probe.prep.pipelines().status().result_ready);
        probe.device_return_busy = true;
        probe.device_grant_busy = false;
        for (unsigned turn = 0u; turn < 12u; ++turn) probe.turn();
        TEST_EXPECT(test, probe.prep.pipelines().status().result_ready && SDevicePeerTestAccess::grant_exposed(owner));
        TEST_EXPECT(test, !owner.pipelines().unresolved_children() && !pipeline_tests::native_calls());
        probe.device_return_busy = false;
        SPipelineResult cancelled;
        TEST_EXPECT(test, finish(cancelled));
        TEST_EXPECT(test, (cancelled.outcome == EPipelineOutcome::cancelled) && cancelled.cleanup_complete && !cancelled.created);
        // The cancelled candidate has no children. The context remains usable.
        SDeviceAccess retained;
        TEST_EXPECT(test, probe.prep.devices().query(&copy_device_access, &retained));
        probe.prep.close();
        owner.close();
        for (unsigned turn = 0u; turn < 100u; ++turn) probe.turn();
        TEST_EXPECT(test, !owner.pending() && !probe.prep.pending() && !vulkan_tests::driver().live);
        return;
    }
    if (child_cancel)
    {
        for (unsigned turn = 0u; !owner.pipelines().unresolved_children() && (turn < 1600u); ++turn) probe.turn();
        TEST_EXPECT(test, owner.pipelines().unresolved_children());
        TEST_EXPECT(test, probe.prep.pipelines().cancel(1u));
        SPipelineResult cancelled;
        TEST_EXPECT(test, finish(cancelled));
        TEST_EXPECT(test, (cancelled.outcome == EPipelineOutcome::cancelled) && cancelled.cleanup_complete && !cancelled.created);
        TEST_EXPECT(test, !owner.pipelines().unresolved_children() && !pipeline_tests::native_calls());
        probe.prep.close();
        owner.close();
        for (unsigned turn = 0u; turn < 100u; ++turn) probe.turn();
        TEST_EXPECT(test, !owner.pending() && !probe.prep.pending() && !vulkan_tests::driver().live);
        return;
    }
    if (pressure)
    {
        const unsigned offer = static_cast<unsigned>(EPipelineMessage::offer);
        const unsigned accepted = static_cast<unsigned>(EPipelineMessage::accepted);
        const std::uint64_t resource = pipelines.status().resources[0];
        for (unsigned turn = 0u; (probe.pipeline_pressure[offer] == 3u) && (turn < 1600u); ++turn) probe.turn();
        TEST_EXPECT(test, (probe.pipeline_pressure[offer] < 3u) && !probe.pipeline_posts[offer] && !pipelines.status().exposed &&
            (pipeline_tests::live_native_children() == 3u));
        check_candidate(resource);
        probe.turn();
        TEST_EXPECT(test, (pipelines.status().occupied == 1u) && (pipeline_tests::live_native_children() == 3u));
        for (unsigned turn = 0u; (probe.pipeline_pressure[accepted] == 3u) && (turn < 12u); ++turn) probe.turn();
        TEST_EXPECT(test, (probe.pipeline_pressure[accepted] < 3u) && (pipelines.status().exposed == 1u) && !owner.pipelines().current() &&
            !probe.pipeline_posts[accepted] && (pipeline_tests::live_native_children() == 3u));
        check_candidate(resource);
    }
    if (basic)
    {
        const std::uint64_t resource = pipelines.status().resources[0];
        check_late_cancel(EPipelineMessage::accepted, 1u);
        TEST_EXPECT(test, pipelines.prepared(resource, EPipelineKind::graphics_triangle));
        TEST_EXPECT(test, !pipelines.status().closing && (owner.pipelines().current() == resource));
    }
    if (coexist)
    {
        for (unsigned turn = 0u; !probe.prep.pipelines().status().job_pending && (turn < 1600u); ++turn) probe.turn();
        TEST_EXPECT(test, probe.prep.pipelines().status().job_pending);
        ShaderCompileRequest shader;
        bundle::CBundleView view;
        TEST_EXPECT(test, pipeline_tests::inputs(shader_backing, view, shader.input));
        shader.bundle = CAssetId{ 91u };
        TextureEncodeRequest pixels;
        TEST_EXPECT(test, pixels.input.allocate(16u, 4u, 16u));
        for (std::size_t row = 0u; row < 4u; ++row) std::memset(pixels.input.row_data(row), 255, 16u);
        TEST_EXPECT(test, rendering::basis_codec::encode_ktx2({ pixels.input.const_view() }, {}, texture_backing) == ETextureStatus::success);
        rendering::CResourceRequests& resources = rendering::SRenderPrepTestAccess::requests(probe.pipeline_domain);
        TEST_EXPECT(test, resources.submit(std::move(shader), 91));
        TEST_EXPECT(test, resources.submit(TextureDecodeRequest{ CAssetId{ 92u } }, 92));
        TEST_EXPECT(test, probe.pipeline_assets.size() == 2u);
        const std::vector<threading::CErasedPodMsg> requests = std::move(probe.pipeline_assets);
        probe.pipeline_assets.clear();
        for (const threading::CErasedPodMsg& message : requests)
        {
            AssetAcquireRequest acquire;
            TEST_EXPECT(test, message.copy_payload_to(acquire));
            AssetAcquireResult result;
            result.acquisition = CAssetAcquisitionId{ acquire.source.query_value() };
            result.view = acquire.view;
            result.status = EAssetStatus::success;
            result.views = (acquire.view == EAssetAcquireView::bundle) ? AssetAcquiredViews{ view } :
                AssetAcquiredViews{ texture_backing.buffer.const_view() };
            TEST_EXPECT(test, probe.pipeline_domain.host(threading::make_pod_message(message.query_async_slot(), result)));
        }
        TEST_EXPECT(test, probe.batch.outstanding() == 4u);
        probe.pipeline_hold_batch = false;
    }
    for (unsigned turn = 0u; !probe.prep.pipelines().status().result_ready && (turn < 1600u); ++turn) probe.turn();
    TEST_EXPECT(test, probe.prep.pipelines().status().result_ready);
    // An unconsumed terminal still occupies the single preparation operation.
    TEST_EXPECT(test, prepare(2u) == EPipelineOutcome::busy);
    SPipelineResult first;
    TEST_EXPECT(test, finish(first));
    TEST_EXPECT(test, !SPipelineTestAccess::stage(pipelines));
    if (basic || pressure)
    {
        TEST_EXPECT(test, !pipelines.cancel(first.correlation) && !pipelines.take_result(first));
        TEST_EXPECT(test, !first.cleanup_complete && (pipelines.status().current[0] == first.resource));
    }
    if (missing_compiler)
    {
        TEST_EXPECT(test, (first.outcome == EPipelineOutcome::compilation_failed) &&
            (first.original[0].compilation.status == shader::EStatus::compiler_unavailable));
        TEST_EXPECT(test, first.cleanup_complete && !first.created && !first.accepted && !pipeline_tests::native_calls());
        TEST_EXPECT(test, !probe.batch.outstanding());
        probe.prep.close();
        owner.close();
        for (unsigned turn = 0u; turn < 100u; ++turn) probe.turn();
        TEST_EXPECT(test, !owner.pending() && !probe.prep.pending() && !vulkan_tests::driver().live);
        return;
    }
    if (ineligible)
    {
        TEST_EXPECT(test, (first.outcome != EPipelineOutcome::success) && !first.created && !first.accepted && first.cleanup_complete);
        TEST_EXPECT(test, !pipeline_tests::native_calls() && !pipeline_tests::live_native_children());
        TEST_EXPECT(test, !probe.pipeline_posts[static_cast<unsigned>(EPipelineMessage::offer)]);
        probe.prep.close();
        owner.close();
        for (unsigned turn = 0u; turn < 100u; ++turn) probe.turn();
        TEST_EXPECT(test, !owner.pending() && !probe.prep.pending() && !vulkan_tests::driver().live);
        return;
    }
    std::printf("Pipeline peer first outcome %u created %u accepted %u resource %llu\n", static_cast<unsigned>(first.outcome),
        first.created, first.accepted, static_cast<unsigned long long>(first.resource));
    TEST_EXPECT(test, ((first.outcome == EPipelineOutcome::success) && first.created && first.accepted &&
        (first.submission.status == (queued ? threading::EBatchSubmission::queued : threading::EBatchSubmission::completed_inline))));
    const SPipelineDescriptor* const held = owner.pipelines().acquire(first.resource);
    TEST_EXPECT(test, (held && (owner.pipelines().current(
        compute_replacement ? EPipelineKind::compute_u32 : EPipelineKind::graphics_triangle) == first.resource)));
    if (capability_reuse)
    {
        SDeviceAccess current;
        TEST_EXPECT(test, probe.prep.devices().query(&copy_device_access, &current));
        TEST_EXPECT(test, (std::memcmp(&creation_access, &current, sizeof(current)) == 0) &&
            (device_tests::created_devices() == 1u) && !device_tests::destroyed_devices());
    }
    const std::int32_t first_slot = SPipelineTestAccess::resource_slot(owner.pipelines(), first.resource);
    SPipelineMessage duplicate;
    duplicate.kind = EPipelineMessage::offer;
    duplicate.instance = request.instance;
    duplicate.device = SDevicePeerTestAccess::result(owner).generation;
    duplicate.identity = first.resource;
    duplicate.descriptor_size = sizeof(SPipelineDescriptor);
    duplicate.descriptor = reinterpret_cast<const SPipelineDescriptor*>(std::uintptr_t{ 1u });
    TEST_EXPECT(test, owner.receive(threading::make_pod_message(first_slot, duplicate), false));
    duplicate.kind = EPipelineMessage::accepted;
    duplicate.descriptor_size = 0u;
    duplicate.descriptor = nullptr;
    TEST_EXPECT(test, probe.prep.pipelines().receive(threading::make_pod_message(first_slot, duplicate)));
    duplicate.kind = EPipelineMessage::rejected;
    duplicate.status = static_cast<std::uint32_t>(EPipelineOutcome::rejected);
    TEST_EXPECT(test, !probe.prep.pipelines().receive(threading::make_pod_message(first_slot, duplicate)));
    ++duplicate.device;
    TEST_EXPECT(test, !probe.prep.pipelines().receive(threading::make_pod_message(first_slot, duplicate)));
    TEST_EXPECT(test, (owner.pipelines().current(
        compute_replacement ? EPipelineKind::compute_u32 : EPipelineKind::graphics_triangle) == first.resource) &&
        ((compute_replacement ? compute_tests::peer_live() : pipeline_tests::live_native_children()) == 3u));
    if (worker_loss)
    {
        TEST_EXPECT(test, owner.pipelines().release(first.resource));
        probe.owner_event(modules::EExecutionEvent::stop);
        probe.owner_event(modules::EExecutionEvent::connection_closing, probe.owner_link());
        TEST_EXPECT(test, probe.owner_retirements == 1u);
        modules::SInvocation retired;
        retired.event = modules::EExecutionEvent::connection_retired;
        retired.notification = probe.owner_link();
        TEST_EXPECT(test, owner_worker.dispatch(retired, probe.owner_progress) == modules::EExecutionStatus::failed);
        TEST_EXPECT(test, !probe.owner_progress.work_complete && owner.pending() && owner.pipelines().unresolved_children());
        TEST_EXPECT(test, vulkan_tests::driver().live && !device_tests::destroyed_devices() &&
            (pipeline_tests::live_native_children() == 3u));
        std::puts("Controlled retirement notification: production worker escalated unresolved native children; parents retained");
        const int result = test.report("VulkanPipelineWorkerLoss");
        std::fflush(nullptr);
        // No clean proof exists. This failure subprocess must retain all backing.
        std::_Exit(result ? result : 23);
    }
    if (cancellation)
    {
        const unsigned offer = static_cast<unsigned>(EPipelineMessage::offer);
        const unsigned accepted = static_cast<unsigned>(EPipelineMessage::accepted);
        const unsigned rejected = static_cast<unsigned>(EPipelineMessage::rejected);
        const unsigned withdraw = static_cast<unsigned>(EPipelineMessage::withdraw);
        const unsigned retired = static_cast<unsigned>(EPipelineMessage::retired);
        const auto cancel_candidate = [&](const std::uint64_t correlation)
        {
            const std::uint64_t resource = pipelines.status().resources[1];
            check_candidate(resource);
            TEST_EXPECT(test, !pipelines.cancel(resource));
            TEST_EXPECT(test, pipelines.cancel(correlation));
            TEST_EXPECT(test, !pipelines.cancel(correlation));
            TEST_EXPECT(test, pipeline_tests::live_native_children() == 6u);
            return resource;
        };
        const auto cancelled = [&](const std::uint64_t correlation, const std::uint64_t resource, const bool installed)
        {
            SPipelineResult result;
            TEST_EXPECT(test, finish(result));
            TEST_EXPECT(test, (result.correlation == correlation) && (result.resource == resource) &&
                (result.outcome == EPipelineOutcome::cancelled) && result.created &&
                (result.accepted == installed) && result.cleanup_complete);
            TEST_EXPECT(test, !pipelines.take_result(result) && !pipelines.cancel(correlation));
            TEST_EXPECT(test, (pipeline_tests::live_native_children() == 3u) && (pipelines.status().occupied == 1u));
            if (!installed)
            {
                TEST_EXPECT(test, !probe.pipeline_posts[withdraw] && !probe.pipeline_posts[retired] &&
                    (pipelines.status().current[0] == first.resource) && (owner.pipelines().current() == first.resource));
                TEST_EXPECT(test, owner.pipelines().acquire(first.resource) == held);
                TEST_EXPECT(test, owner.pipelines().release(first.resource));
            }
        };

        // No publication. Prep can dispose of the candidate locally.
        probe.pipeline_pressure[offer] = UINT_MAX;
        TEST_EXPECT(test, prepare(11u) == EPipelineOutcome::success);
        for (unsigned turn = 0u; (probe.pipeline_pressure[offer] == UINT_MAX) && (turn < 1600u); ++turn) probe.turn();
        TEST_EXPECT(test, (probe.pipeline_pressure[offer] < UINT_MAX) && (pipelines.status().exposed == 1u));
        const std::uint64_t local = cancel_candidate(11u);
        probe.pipeline_pressure[offer] = 0u;
        cancelled(11u, local, false);
        TEST_EXPECT(test, probe.pipeline_posts[offer] == 1u);

        // Even a rejected offer borrows the descriptor until the reply arrives.
        probe.pipeline_mutation = 1u;
        probe.pipeline_pressure[rejected] = UINT_MAX;
        TEST_EXPECT(test, prepare(12u) == EPipelineOutcome::success);
        for (unsigned turn = 0u; (probe.pipeline_pressure[rejected] == UINT_MAX) && (turn < 1600u); ++turn) probe.turn();
        TEST_EXPECT(test, (probe.pipeline_pressure[rejected] < UINT_MAX) && (pipelines.status().exposed == 2u));
        const std::uint64_t exposed = cancel_candidate(12u);
        probe.turn();
        TEST_EXPECT(test, !pipelines.status().result_ready && (pipelines.status().exposed == 2u) &&
            (pipeline_tests::live_native_children() == 6u));
        probe.pipeline_pressure[rejected] = probe.pipeline_mutation = 0u;
        cancelled(12u, exposed, false);
        TEST_EXPECT(test, probe.pipeline_posts[rejected] == 1u);

        // Rendering has published acceptance, but Prep has yet to consume it.
        TEST_EXPECT(test, prepare(13u) == EPipelineOutcome::success);
        for (unsigned turn = 0u; (probe.pipeline_posts[accepted] == 1u) && (turn < 1600u); ++turn) probe.turn();
        const std::uint64_t replacement = cancel_candidate(13u);
        TEST_EXPECT(test, (owner.pipelines().current() == replacement) && (pipelines.status().accepted == 1u));
        TEST_EXPECT(test, !owner.pipelines().acquire(first.resource));
        TEST_EXPECT(test, owner.pipelines().acquire(replacement));
        probe.pipeline_pressure[withdraw] = 2u;
        probe.pipeline_pressure[retired] = UINT_MAX;
        for (unsigned turn = 0u; turn < 12u; ++turn) probe.turn();
        TEST_EXPECT(test, !owner.pipelines().current() && !pipelines.status().current[0] &&
            (probe.pipeline_posts[withdraw] == 1u) && !probe.pipeline_posts[retired] &&
            !pipelines.status().result_ready && (pipeline_tests::live_native_children() == 6u));
        TEST_EXPECT(test, owner.pipelines().release(replacement));
        for (unsigned turn = 0u; turn < 4u; ++turn) probe.turn();
        TEST_EXPECT(test, (probe.pipeline_pressure[retired] < UINT_MAX) && !pipelines.status().result_ready &&
            (pipelines.status().occupied == 2u) && (pipeline_tests::live_native_children() == 3u));
        probe.pipeline_pressure[retired] = 0u;
        cancelled(13u, replacement, true);
        TEST_EXPECT(test, (probe.pipeline_posts[retired] == 1u) && !owner.pipelines().current() &&
            !pipelines.status().current[0] && (pipelines.status().closing == 1u));
        TEST_EXPECT(test, owner.pipelines().release(first.resource));
        for (unsigned turn = 0u; turn < 12u; ++turn) probe.turn();
        TEST_EXPECT(test, (probe.pipeline_posts[offer] == 3u) && (probe.pipeline_posts[accepted] == 2u) &&
            (probe.pipeline_posts[retired] == 2u) && (probe.pipeline_posts[withdraw] == 1u));
        TEST_EXPECT(test, !pipeline_tests::live_native_children() && !pipelines.pending() &&
            !owner.pipelines().unresolved_children());
        probe.prep.close();
        owner.close();
        for (unsigned turn = 0u; turn < 100u; ++turn) probe.turn();
        TEST_EXPECT(test, !owner.pending() && !probe.prep.pending() && !vulkan_tests::driver().live);
        return;
    }
    if (reject_case)
    {
        const unsigned group = rejected_wake ? 0u : static_cast<unsigned>(scenario[21] - '0');
        TEST_EXPECT(test, group < 3u);
        const unsigned count = (group == 2u) ? 2u : 6u;
        for (unsigned index = 1u; index <= count; ++index)
        {
            probe.pipeline_mutation = index + (group * 6u);
            TEST_EXPECT(test, prepare(index + 1u) == EPipelineOutcome::success);
            if (index == 1u) check_late_cancel(EPipelineMessage::rejected, (index + 1u));
            SPipelineResult rejected;
            TEST_EXPECT(test, finish(rejected));
            TEST_EXPECT(test, !pipelines.take_result(rejected));
            TEST_EXPECT(test, (rejected.outcome == EPipelineOutcome::rejected) && rejected.created && !rejected.accepted && rejected.cleanup_complete);
            TEST_EXPECT(test, (owner.pipelines().current() == first.resource) && (pipeline_tests::live_native_children() == 3u));
            TEST_EXPECT(test, owner.pipelines().acquire(first.resource) == held);
            TEST_EXPECT(test, owner.pipelines().release(first.resource));
        }
        probe.pipeline_mutation = 0u;
        TEST_EXPECT(test, owner.pipelines().release(first.resource));
        probe.prep.close();
        owner.close();
        for (unsigned turn = 0u; turn < 100u; ++turn) probe.turn();
        TEST_EXPECT(test, !owner.pending() && !probe.prep.pending() && !pipeline_tests::live_native_children());
        if (rejected_wake)
        {
            TEST_EXPECT(test, probe.pipeline_wake_triggered && probe.owner_failure_observed);
        }
        return;
    }
    if (coexist)
    {
        TEST_EXPECT(test, (probe.pipeline_routes == 7u) && (probe.pipeline_assets.size() == 2u));
        rendering::CResourceRequests& resources = rendering::SRenderPrepTestAccess::requests(probe.pipeline_domain);
        for (const threading::CErasedPodMsg& message : probe.pipeline_assets)
        {
            AssetReleaseRequest release;
            TEST_EXPECT(test, message.copy_payload_to(release));
            TEST_EXPECT(test, probe.pipeline_domain.host(threading::make_pod_message(message.query_async_slot(),
                AssetReleaseResult{ release.acquisition, EAssetStatus::success })));
            rendering::SResourceResult result;
            std::int32_t correlation{ -1 };
            // The test caller consumes its own resource result before another
            // facade turn; the facade alone consumed all batch completions.
            TEST_EXPECT(test, resources.receive(result, correlation));
            TEST_EXPECT(test, (result.status == EAssetStatus::success) && ((correlation == 91) || (correlation == 92)));
            TEST_EXPECT(test, result.kind == ((correlation == 91) ? rendering::EResourceKind::shader_group : rendering::EResourceKind::decoded_texture));
        }
        probe.pipeline_assets.clear();
        TEST_EXPECT(test, !resources.pending() && !resources.jobs_pending() && !resources.failed());
        TEST_EXPECT(test, !probe.batch.outstanding() && !probe.batch.return_publishers());
    }
    if (replacement_case)
    {
        // Cover a replacement queued or offered while the previous resource is pinned.
        {
            probe.pipeline_hold_native = !offer_replacement;
            TEST_EXPECT(test, prepare(2u) == EPipelineOutcome::success);
            bool held_offer{};
            for (unsigned turn = 0u; !probe.pipeline_held_work.object && !held_offer && (turn < 1600u); ++turn)
            {
                probe.turn();
                if (offer_replacement)
                {
                    for (const threading::CErasedPodMsg& message : probe.pods)
                    {
                        SPipelineMessage offered;
                        held_offer |= message.copy_payload_to(offered) && (offered.kind == EPipelineMessage::offer);
                    }
                }
            }
            TEST_EXPECT(test, held_offer || probe.pipeline_held_work.object);
            if (!held_offer && !probe.pipeline_held_work.object)
            {
                return;
            }
        }
        {
            if (!offer_replacement)
            {
                const threading::SBatchWork work = probe.pipeline_held_work;
                work.function(work.object);
                TEST_EXPECT(test, work.requester->complete({ 0u, threading::EBatchCompletion::executed }));
                probe.pipeline_held_work = {};
            }
            SPipelineResult replacement;
            TEST_EXPECT(test, finish(replacement) && replacement.accepted);
            TEST_EXPECT(test, replacement.resource != first.resource);
            TEST_EXPECT(test, probe.prep.pipelines().withdraw(replacement.resource) == EPipelineOutcome::success);
        }
        TEST_EXPECT(test, owner.pipelines().release(first.resource));
        for (unsigned turn = 0u; turn < 40u; ++turn) probe.turn();
        TEST_EXPECT(test, !(compute_replacement ? compute_tests::peer_live() : pipeline_tests::live_native_children()));
        probe.prep.close();
        owner.close();
        for (unsigned turn = 0u; turn < 100u; ++turn) probe.turn();
        TEST_EXPECT(test, !owner.pending() && !probe.prep.pending() && !vulkan_tests::driver().live);
        return;
    }
    if (baseline_case)
    {
        const unsigned variant = static_cast<unsigned>(scenario[23] - '0');
        TEST_EXPECT(test, variant < 5u);
        probe.baseline_fixture = probe.captured_platform = true;
        CBaseline& baseline = probe.prep.baseline();
        TEST_EXPECT(test, baseline.configure(CStringView{ "state:/controlled-baseline.bsd" }));
        TEST_EXPECT(test, baseline.check({ 1u, {}, EDisplayMode::current }) == EAuditOutcome::success);
        SBaselineResult initial;
        TEST_EXPECT(test, finish_baseline(probe, initial));
        TEST_EXPECT(test, initial.adopted && initial.cleanup_complete);
        const std::uint64_t revision = baseline.status().revision;
        const unsigned saves = probe.saves;
        controlled_driver_version(23u);
        probe.save_failure = variant == 2u;
        if (variant == 3u) SBaselineTestAccess::revision(baseline, UINT64_MAX);
        TEST_EXPECT(test, baseline.check({ 2u, {}, EDisplayMode::current }) == EAuditOutcome::success);
        bool limited{};
        for (unsigned turn = 0u; (SBaselineTestAccess::phase(baseline) != 10u) && (turn < 20000u); ++turn)
        {
            probe.turn();
        }
        if (variant == 4u)
        {
            limited = SBaselineTestAccess::limit_comparison(baseline);
            TEST_EXPECT(test, limited);
        }
        if (variant == 1u) TEST_EXPECT(test, baseline.cancel(2u) == EAuditOutcome::success);
        SBaselineResult result;
        TEST_EXPECT(test, finish_baseline(probe, result));
        TEST_EXPECT(test, result.cleanup_complete);
        if (variant != 1u) TEST_EXPECT(test, result.comparison.has_changes || result.comparison.has_unstored_impact);
        TEST_EXPECT(test, baseline.status().revision == ((variant == 3u) ? UINT64_MAX :
            (revision + static_cast<std::uint64_t>(result.adopted))));
        if (!result.adopted) TEST_EXPECT(test, probe.saves == saves);
        TEST_EXPECT(test, result.adopted == ((variant == 0u) || (variant == 2u)));
        if (variant == 1u) TEST_EXPECT(test, result.outcome == EAuditOutcome::cancelled);
        if (variant == 2u) TEST_EXPECT(test, result.save == EBaselineSave::failed);
        if (variant == 3u) TEST_EXPECT(test, result.outcome == EAuditOutcome::exhausted);
        if (variant == 4u) TEST_EXPECT(test, !result.comparison.complete && result.comparison.has_unstored_impact);
        const SPipelineDescriptor* const again = owner.pipelines().acquire(first.resource);
        TEST_EXPECT(test, again && (again == held));
        if (again) TEST_EXPECT(test, owner.pipelines().release(first.resource));
        TEST_EXPECT(test, probe.prep.pipelines().withdraw(first.resource) == EPipelineOutcome::success);
        TEST_EXPECT(test, held && held->objects.pipeline && (pipeline_tests::live_native_children() == 3u));
        TEST_EXPECT(test, owner.pipelines().release(first.resource));
        for (unsigned turn = 0u; turn < 40u; ++turn) probe.turn();
        TEST_EXPECT(test, !pipeline_tests::live_native_children());
        probe.prep.close();
        owner.close();
        for (unsigned turn = 0u; turn < 100u; ++turn) probe.turn();
        TEST_EXPECT(test, !owner.pending() && !probe.prep.pending() && !vulkan_tests::driver().live);
        return;
    }
    if (workers)
    {
        // The second record is executing native creation while Rendering holds
        // the first. The callback thread is controlled, not a Host batch runner.
        probe.pipeline_hold_native = true;
        TEST_EXPECT(test, prepare(2u) == EPipelineOutcome::success);
        for (unsigned turn = 0u; !probe.pipeline_held_work.object && (turn < 1600u); ++turn) probe.turn();
        TEST_EXPECT(test, probe.pipeline_held_work.object != nullptr);
        if (!probe.pipeline_held_work.object) return;
        pipeline_tests::hold_native_callback();
        bool completed{};
        std::thread callback{ [&]()
        {
            tests::TMemoryContextScope memory{ probe.pipeline_held_work.memory_context };
            tests::TModuleIdScope module{ module_ids::rendering };
            probe.pipeline_held_work.function(probe.pipeline_held_work.object);
            completed = probe.pipeline_held_work.requester->complete({ 0u, threading::EBatchCompletion::executed });
        } };
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{ 5 };
        while (!pipeline_tests::native_callback_entered() && (std::chrono::steady_clock::now() < deadline)) std::this_thread::yield();
        const bool entered = pipeline_tests::native_callback_entered();
        // Assertions on the shared test context occur only after the callback's
        // release/acquire latch proves its own assertions have finished.
        if (!entered)
        {
            pipeline_tests::release_native_callback();
            callback.join();
            TEST_EXPECT(test, entered);
            return;
        }
        TEST_EXPECT(test, (pipeline_tests::live_native_children() == 7u) &&
            (probe.prep.pipelines().status().occupied == 2u) && owner.pipelines().unresolved_children());
        for (unsigned read = 0u; read < 16u; ++read)
        {
            TEST_EXPECT(test, owner.pipelines().acquire(first.resource) == held);
            TEST_EXPECT(test, owner.pipelines().release(first.resource));
        }
        modules::SExecutionNotification preparation;
        preparation.instance = { 8u };
        preparation.preparation = 88u;
        if (owner_first)
        {
            preparation.first = { 9u };
            probe.owner_event(modules::EExecutionEvent::prepare_shutdown, preparation);
            preparation.first = { 10u };
            probe.worker_event(modules::EExecutionEvent::prepare_shutdown, preparation);
        }
        else
        {
            preparation.first = { 10u };
            probe.worker_event(modules::EExecutionEvent::prepare_shutdown, preparation);
            preparation.first = { 9u };
            probe.owner_event(modules::EExecutionEvent::prepare_shutdown, preparation);
        }
        for (unsigned turn = 0u; turn < 32u; ++turn) probe.turn();
        TEST_EXPECT(test, ((probe.owner_markers == 1u) && (probe.worker_markers == 1u)));
        TEST_EXPECT(test, ((probe.owner_progress.disposition == modules::EPreparationDisposition::pending) &&
            (probe.worker_progress.disposition == modules::EPreparationDisposition::pending)));
        TEST_EXPECT(test, !owner.pipelines().acquire(first.resource));
        TEST_EXPECT(test, (held && held->objects.pipeline && (pipeline_tests::live_native_children() == 7u) &&
            !device_tests::destroyed_devices() && vulkan_tests::driver().live));
        pipeline_tests::release_native_callback();
        callback.join();
        TEST_EXPECT(test, completed);
        for (unsigned turn = 0u; turn < 32u; ++turn) probe.turn();
        TEST_EXPECT(test, (pipeline_tests::live_native_children() == 3u) && !device_tests::destroyed_devices());
        TEST_EXPECT(test, !probe.batch.outstanding() && !probe.batch.return_publishers());
        TEST_EXPECT(test, owner.pipelines().release(first.resource));
        for (unsigned turn = 0u; turn < 2000u; ++turn)
        {
            probe.turn();
            if ((probe.owner_progress.disposition == modules::EPreparationDisposition::complete) &&
                (probe.worker_progress.disposition == modules::EPreparationDisposition::complete))
            {
                break;
            }
        }
        TEST_EXPECT(test, ((probe.owner_progress.disposition == modules::EPreparationDisposition::complete) &&
            (probe.worker_progress.disposition == modules::EPreparationDisposition::complete)));
        TEST_EXPECT(test, (!pipeline_tests::live_native_children() && !owner.pending() && !probe.prep.pending() &&
            !vulkan_tests::driver().live && (device_tests::created_devices() == device_tests::destroyed_devices())));
        probe.owner_event(modules::EExecutionEvent::stop);
        probe.worker_event(modules::EExecutionEvent::stop);
        TEST_EXPECT(test, probe.owner_progress.work_complete && probe.worker_progress.work_complete);
        return;
    }
    if (terminals)
    {
        const VkPipeline original_pipeline = held ? held->objects.pipeline : VkPipeline{};
        for (std::uint64_t operation = 2u; operation < 9u; ++operation)
        {
            probe.pipeline_hold_batch = operation == 5u;
            if (operation == 2u) probe.pipeline_completion = threading::EBatchCompletion::discarded_requester_exiting;
            if (operation == 3u) probe.pipeline_completion = threading::EBatchCompletion::discarded_context_install_failed;
            if (operation == 4u) pipeline_tests::fail_next_native();
            if (operation == 7u) requests.fail_on = requests.attempts;
            if (operation == 8u) probe.batch.close_admission();
            TEST_EXPECT(test, prepare(operation) == EPipelineOutcome::success);
            if (operation == 6u)
            {
                check_candidate(pipelines.status().resources[1]);
                TEST_EXPECT(test, probe.prep.pipelines().cancel(operation));
                TEST_EXPECT(test, !probe.prep.pipelines().cancel(operation));
            }
            if (operation == 5u)
            {
                for (unsigned turn = 0u; !probe.prep.pipelines().status().job_pending && (turn < 1600u); ++turn) probe.turn();
                TEST_EXPECT(test, probe.prep.pipelines().status().job_pending);
                check_candidate(pipelines.status().resources[1]);
                TEST_EXPECT(test, probe.prep.pipelines().cancel(operation));
                TEST_EXPECT(test, probe.batch.outstanding() == 1u);
                TEST_EXPECT(test, probe.prep.pipelines().status().occupied == 2u);
                TEST_EXPECT(test, !probe.prep.pipelines().take_result(first));
                collect_cancelled_stage(probe, stage_context);
                probe.pipeline_hold_batch = false;
            }
            SPipelineResult failed;
            TEST_EXPECT(test, finish(failed));
            constexpr EPipelineOutcome expected[]{
                EPipelineOutcome::batch_discarded, EPipelineOutcome::batch_discarded, EPipelineOutcome::native_failed,
                EPipelineOutcome::cancelled, EPipelineOutcome::cancelled, EPipelineOutcome::allocation_failed,
                EPipelineOutcome::batch_rejected
            };
            TEST_EXPECT(test, failed.outcome == expected[operation - 2u]);
            TEST_EXPECT(test, !SPipelineTestAccess::stage(pipelines) && stage_context.is_attribution_empty());
            if (operation == 5u)
            {
                TEST_EXPECT(test, (failed.original[0].compilation.status == shader::EStatus::success) &&
                    (failed.runtime[0].status == shader::EStatus::success));
            }
            if (operation == 7u)
            {
                TEST_EXPECT(test, requests.failed && (requests.attempts == 1u) &&
                    (requests.bytes == SPipelineTestAccess::stage_bytes(stage_context)));
            }
            TEST_EXPECT(test, (!failed.accepted && failed.cleanup_complete && (pipeline_tests::live_native_children() == 3u)));
            TEST_EXPECT(test, (owner.pipelines().current() == first.resource) && held && (held->objects.pipeline == original_pipeline));
            const SPipelineDescriptor* const current = owner.pipelines().acquire(first.resource);
            TEST_EXPECT(test, current == held);
            if (current) TEST_EXPECT(test, owner.pipelines().release(first.resource));
            TEST_EXPECT(test, !probe.prep.pipelines().take_result(failed));
            TEST_EXPECT(test, !probe.batch.outstanding() && !probe.batch.return_publishers());
        }
        TEST_EXPECT(test, owner.pipelines().release(first.resource));
        TEST_EXPECT(test, probe.prep.pipelines().withdraw(first.resource) == EPipelineOutcome::success);
        for (unsigned turn = 0u; turn < 40u; ++turn) probe.turn();
        TEST_EXPECT(test, (!pipeline_tests::live_native_children() && !owner.pipelines().pending() && !probe.prep.pipelines().pending()));
        probe.prep.close();
        owner.close();
        for (unsigned turn = 0u; turn < 100u; ++turn) probe.turn();
        TEST_EXPECT(test, (!owner.pending() && !probe.prep.pending() && !vulkan_tests::driver().live));
        return;
    }
    TEST_EXPECT(test, prepare(2u) == EPipelineOutcome::success);
    SPipelineResult second;
    TEST_EXPECT(test, finish(second));
    TEST_EXPECT(test, ((second.outcome == EPipelineOutcome::success) && second.accepted &&
        (second.resource != first.resource) && (owner.pipelines().current() == second.resource)));
    TEST_EXPECT(test, prepare(3u) == EPipelineOutcome::busy);
    for (unsigned turn = 0u; turn < 12u; ++turn) probe.turn();
    TEST_EXPECT(test, !owner.pipelines().acquire(first.resource));
    TEST_EXPECT(test, (held && held->objects.pipeline && (pipeline_tests::live_native_children() == 6u)));
    TEST_EXPECT(test, owner.pipelines().release(first.resource));
    for (unsigned turn = 0u; turn < 12u; ++turn) probe.turn();
    TEST_EXPECT(test, pipeline_tests::live_native_children() == 3u);
    duplicate.kind = EPipelineMessage::accepted;
    duplicate.status = 0u;
    --duplicate.device;
    TEST_EXPECT(test, !probe.prep.pipelines().receive(threading::make_pod_message(first_slot, duplicate)));
    duplicate.kind = EPipelineMessage::offer;
    duplicate.descriptor_size = sizeof(SPipelineDescriptor);
    duplicate.descriptor = reinterpret_cast<const SPipelineDescriptor*>(std::uintptr_t{ 1u });
    TEST_EXPECT(test, !owner.receive(threading::make_pod_message(first_slot, duplicate), false));
    TEST_EXPECT(test, (owner.pipelines().current() == second.resource) && (pipeline_tests::live_native_children() == 3u));
    TEST_EXPECT(test, probe.prep.pipelines().withdraw(first.resource) == EPipelineOutcome::not_pending);
    TEST_EXPECT(test, probe.prep.pipelines().withdraw(second.resource) == EPipelineOutcome::success);
    for (unsigned turn = 0u; turn < 32u; ++turn) probe.turn();
    TEST_EXPECT(test, (!pipeline_tests::live_native_children() && !owner.pipelines().pending() && !probe.prep.pipelines().pending()));
    TEST_EXPECT(test, !probe.batch.outstanding() && !probe.batch.return_publishers());
    if (wake_case)
    {
        TEST_EXPECT(test, probe.pipeline_wake_triggered && (probe.prep_failure_observed || probe.owner_failure_observed));
    }
    TEST_EXPECT(test, (probe.pipeline_posts[static_cast<unsigned>(EPipelineMessage::offer)] == 2u) &&
        (probe.pipeline_posts[static_cast<unsigned>(EPipelineMessage::accepted)] == 2u) &&
        (probe.pipeline_posts[static_cast<unsigned>(EPipelineMessage::retired)] == 2u));
    // Layout rejects precede pointer access. An exact-size envelope still needs
    // a valid descriptor prefix; these eight actual bytes are the entire object.
    SPipelineMessage offer;
    offer.kind = EPipelineMessage::offer;
    offer.instance = offer.device = 1u;
    offer.identity = 100u;
    offer.descriptor_size = sizeof(SPipelineDescriptor);
    offer.descriptor = reinterpret_cast<const SPipelineDescriptor*>(std::uintptr_t{ 1u });
    const auto reject_layout = [&](const SPipelineMessage invalid)
    {
        TEST_EXPECT(test, !owner.receive(threading::make_pod_message(100, invalid), false));
        TEST_EXPECT(test, !owner.pipelines().pending());
    };
    SPipelineMessage invalid = offer;
    invalid.size = 47u;
    reject_layout(invalid);
    invalid = offer;
    invalid.version = 2u;
    reject_layout(invalid);
    invalid = offer;
    invalid.descriptor_size = 8u;
    reject_layout(invalid);
    invalid = offer;
    invalid.reserved = 1u;
    reject_layout(invalid);
    invalid = offer;
    invalid.flags = 1u;
    reject_layout(invalid);
    alignas(SPipelineDescriptor) const std::uint32_t short_descriptor[]{ 8u, 1u };
    offer.descriptor = reinterpret_cast<const SPipelineDescriptor*>(short_descriptor);
    TEST_EXPECT(test, owner.receive(threading::make_pod_message(100, offer), false));
    for (unsigned turn = 0u; probe.replies.empty() && (turn < 5u); ++turn)
    {
        TEST_EXPECT(test, owner.pipelines().service(probe.owner_communication, { 71u }));
    }
    SPipelineMessage rejected;
    TEST_EXPECT(test, (!probe.replies.empty() && probe.replies.back().copy_payload_to(rejected) &&
        (rejected.kind == EPipelineMessage::rejected)));
    probe.replies.clear();
    TEST_EXPECT(test, !owner.receive(threading::make_pod_message(100, offer), false));
    TEST_EXPECT(test, !owner.pipelines().pending());
    // A stale envelope is rejected without touching this deliberately invalid
    // descriptor address, even though its size/version envelope is well formed.
    offer.instance = 999u;
    offer.identity = 101u;
    offer.descriptor = reinterpret_cast<const SPipelineDescriptor*>(std::uintptr_t{ 1u });
    TEST_EXPECT(test, owner.receive(threading::make_pod_message(101, offer), false));
    TEST_EXPECT(test, owner.pipelines().service(probe.owner_communication, { 71u }));
    TEST_EXPECT(test, !probe.replies.empty() && probe.replies.back().copy_payload_to(rejected));
    TEST_EXPECT(test, rejected.kind == EPipelineMessage::rejected);
    probe.replies.clear();
    probe.prep.close();
    owner.close();
    for (unsigned turn = 0u; turn < 100u; ++turn) probe.turn();
    TEST_EXPECT(test, (!owner.pending() && !probe.prep.pending() && !vulkan_tests::driver().live));
    TEST_EXPECT(test, device_tests::destroyed_devices() == device_tests::created_devices());
    probe.prep.lost({ { 71u }, { 10u }, { 9u } });
    TEST_EXPECT(test, probe.prep.retired({ { 71u }, { 10u }, { 9u } }));
    TEST_EXPECT(test, !probe.prep.pending());
}

void compute_peer_cases(tests::TTestContext& test, const char* const scenario)
{
    const bool wake_case = (std::strncmp(scenario, "compute-peer-wake-", 18u) == 0) &&
        (std::strlen(scenario) == 19u) && (scenario[18] >= '0') && (scenario[18] <= '3');
    const bool pressure = std::strcmp(scenario, "compute-peer-pressure") == 0;
    const bool cancellation = (std::strcmp(scenario, "compute-peer-cancel") == 0) ||
        (wake_case && (scenario[18] == '1'));
    const bool late_cancel = std::strcmp(scenario, "compute-peer-cancel-late-terminal") == 0;
    const bool cleanup_cancel = std::strcmp(scenario, "compute-peer-cancel-cleanup") == 0;
    const bool mismatch_cancel = std::strcmp(scenario, "compute-peer-cancel-mismatch") == 0;
    const bool malformed_terminal = std::strcmp(scenario, "compute-peer-malformed-terminal") == 0;
    const bool cleanup_parent_hold = std::strcmp(scenario, "compute-peer-cleanup-parent-hold") == 0;
    const bool worker_guard_owner = std::strcmp(scenario, "compute-peer-worker-guards-owner-first") == 0;
    const bool worker_guard_prep = std::strcmp(scenario, "compute-peer-worker-guards-prep-first") == 0;
    const bool worker_guards = worker_guard_owner || worker_guard_prep;
    const bool worker_wake = (std::strncmp(scenario, "compute-peer-worker-wake-", 25u) == 0) &&
        (std::strlen(scenario) == 26u) && (scenario[25] >= '0') && (scenario[25] <= '3');
    const bool prerequisite = (std::strcmp(scenario, "compute-peer-prerequisite-cancel") == 0) || worker_guards;
    const bool publication = std::strcmp(scenario, "compute-peer-publication-cancel") == 0;
    const bool foreign = (std::strcmp(scenario, "compute-peer-foreign-result") == 0) || worker_guards;
    const bool worker_output_owner = std::strcmp(scenario, "compute-peer-worker-output-owner-first") == 0;
    const bool worker_output_prep = std::strcmp(scenario, "compute-peer-worker-output-prep-first") == 0;
    const bool worker_late_owner = std::strcmp(scenario, "compute-peer-worker-late-owner-first") == 0;
    const bool worker_late_prep = std::strcmp(scenario, "compute-peer-worker-late-prep-first") == 0;
    const bool worker_late = worker_late_owner || worker_late_prep;
    const bool worker_output = worker_output_owner || worker_output_prep || worker_late;
    const bool unconsumed = (std::strcmp(scenario, "compute-peer-unconsumed") == 0) || worker_output;
    const bool duplicate = (std::strcmp(scenario, "compute-peer-duplicate-terminal") == 0) || worker_guards;
    const bool busy_conflict = std::strcmp(scenario, "compute-peer-busy-conflict") == 0;
    const bool graphics_reserved = std::strcmp(scenario, "compute-peer-graphics-reserved") == 0;
    const bool graphics_effect = std::strcmp(scenario, "compute-peer-graphics-effect") == 0;
    const bool environment_restart = std::strcmp(scenario, "compute-peer-environment-restart") == 0;
    const bool mixed_unstored = std::strcmp(scenario, "compute-peer-mixed-unstored") == 0;
    const bool environment_effect = (std::strcmp(scenario, "compute-peer-environment-effect") == 0) ||
        environment_restart || mixed_unstored;
    const bool retained_map = std::strcmp(scenario, "compute-peer-map-retained") == 0;
    const bool retained_status = std::strcmp(scenario, "compute-peer-retained-status") == 0;
    const bool withdraw_held = std::strcmp(scenario, "compute-peer-withdraw-held") == 0;
    const bool limits = std::strcmp(scenario, "compute-peer-limits") == 0;
    const bool replace_compute = std::strcmp(scenario, "compute-peer-replace-compute") == 0;
    const bool coexist = (std::strcmp(scenario, "compute-peer-coexist") == 0) ||
        graphics_effect || replace_compute;
    const bool owner_first = std::strcmp(scenario, "compute-peer-held-owner-first") == 0;
    const bool prep_first = std::strcmp(scenario, "compute-peer-held-prep-first") == 0;
    const bool worker_loss = std::strcmp(scenario, "compute-peer-worker-loss") == 0;
    const bool workers = owner_first || prep_first || worker_loss || worker_output || worker_guards || worker_wake;
    const bool basic = (std::strcmp(scenario, "compute-peer") == 0) || wake_case;
    const bool known = basic || pressure || cancellation || late_cancel || cleanup_cancel ||
        mismatch_cancel || malformed_terminal || cleanup_parent_hold || prerequisite || publication || foreign ||
        unconsumed || duplicate || busy_conflict || graphics_reserved || coexist || environment_effect ||
        retained_map || retained_status || withdraw_held || limits || workers;
    TEST_EXPECT(test, known);
    if (!known) return;
    SProbe probe{ test };
    static constexpr unsigned k_poll_turn_shift = 7u;
    static constexpr unsigned k_poll_turn_mask = (1u << k_poll_turn_shift) - 1u;
    const auto paced_turn = [&](const unsigned turn)
    {
        probe.turn();
        // Only a later fence-status call proves execution. This permits the
        // production absolute 1 ms wake to elapse in optimized test builds.
        if ((turn & k_poll_turn_mask) == k_poll_turn_mask)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds{ 1 });
        }
    };
    if (wake_case) probe.compute_wake_kind = scenario[18] - '0';
    if (worker_wake)
    {
        probe.compute_wake_kind = scenario[25] - '0';
    }
    if (pressure)
    {
        probe.compute_pressure[static_cast<unsigned>(EComputeMessage::start)] = 2u;
        probe.compute_pressure[static_cast<unsigned>(EComputeMessage::result)] = 2u;
        probe.compute_pressure[static_cast<unsigned>(EComputeMessage::result_returned)] = 2u;
    }
    if (worker_output)
    {
        probe.compute_pressure[static_cast<unsigned>(EComputeMessage::result_returned)] = 100000u;
        if (worker_late) probe.compute_pressure[static_cast<unsigned>(EComputeMessage::result)] = 100000u;
    }
    probe.batch_shared.runner_count = 1u;
    probe.pipeline_mode = true;
    probe.prep.bind(probe.pipeline_domain);
    TEST_EXPECT(test, probe.pipeline_domain.start());
    device_audit_dispatch = controlled_setup();
    controlled_compute_atom(64u);
    if (cleanup_parent_hold) controlled_compute_noncoherent();
    device_creation_dispatch = device_tests::controlled_dispatch(test);
    const PFN_vkGetDeviceProcAddr pipeline = pipeline_tests::controlled_native(test);
    device_tests::pipeline_dispatch(compute_tests::peer_native(test, pipeline));
    if (cleanup_parent_hold) compute_tests::peer_noncoherent();
    vulkan_tests::driver() = {};
    vulkan_tests::driver().supplementary = &device_supplement;
    const SLoader loader = vulkan_tests::loader();
    COwnerPeer direct_owner{ loader, probe.owner_communication };
    rendering::SWorkerConfiguration owner_configuration{ { 8u }, thread_ids::rendering };
    modules::SExecutionContext owner_context = probe.context;
    owner_context.endpoint = { 9u };
    owner_context.address = system_ids::ops::make_system_id(module_ids::rendering, thread_ids::rendering);
    owner_context.creation_context = &owner_configuration;
    owner_context.communication = &probe.owner_communication;
    TDeviceWorker owner_worker{ owner_context };
    COwnerPeer& owner = workers ? owner_worker.peer_work() : direct_owner;
    probe.device_owner = &owner;
    if (workers)
    {
        probe.compute_worker_budget = true;
        probe.device_worker = &owner_worker;
        probe.start_worker();
        probe.owner_event(modules::EExecutionEvent::start);
        modules::SExecutionNotification participation;
        participation.correlation = 0;
        participation.connection_status = connections::EStatus::success;
        probe.owner_event(modules::EExecutionEvent::participation, participation);
        probe.owner_event(modules::EExecutionEvent::connection_offered, probe.owner_link());
        probe.owner_event(modules::EExecutionEvent::connection_available, probe.owner_link());
        TEST_EXPECT(test, probe.owner_progress.ready);
    }
    else owner.activate({ { 71u }, { 9u }, { 10u } });
    TEST_EXPECT(test, owner.begin(EControl::ensure, 0u, {}) == EOutcome::success);
    SMessage instance;
    for (unsigned turn = 0u; !instance.generation && (turn < 40u); ++turn)
    {
        bool continuation{};
        TEST_EXPECT(test, owner.service_local(continuation));
        (void)owner.take_result(instance);
    }
    TEST_EXPECT(test, (instance.outcome == EOutcome::success) && (instance.generation == 1u));
    SDeviceRequest request;
    request.instance = instance.generation;
    request.purposes = k_purpose_compute;
    CBakedDocumentBlock source;
    bundle::CBundleView sources;
    shader::CCompileRequest compilation;
    TEST_EXPECT(test, pipeline_tests::compute_inputs(source, sources, compilation));
    TEST_EXPECT(test, probe.prep.pipelines().prepare(1u, request, std::move(source),
        EPipelineKind::compute_u32) == EPipelineOutcome::success);
    SPipelineResult pipeline_result;
    bool prepared{};
    for (unsigned turn = 0u; !prepared && (turn < 2000u); ++turn)
    {
        probe.turn();
        prepared = probe.prep.pipelines().take_result(pipeline_result);
    }
    TEST_EXPECT(test, prepared && (pipeline_result.outcome == EPipelineOutcome::success) &&
        pipeline_result.accepted && (pipeline_result.kind == EPipelineKind::compute_u32) &&
        pipeline_result.resource && (compute_tests::peer_live() == 3u));
    if (prepared && pipeline_result.accepted)
    {
        request.device = 1u;
        if (worker_wake)
        {
            const unsigned kind = static_cast<unsigned>(scenario[25] - '0');
            const bool held = kind == 1u;
            if (held) compute_tests::peer_hold(true);
            TEST_EXPECT(test, probe.prep.compute().start(pipeline_result.resource, request) == EComputeOutcome::success);
            if (held)
            {
                for (unsigned turn = 0u; !compute_tests::peer_submits() && (turn < 5000u); ++turn) probe.turn();
                TEST_EXPECT(test, (compute_tests::peer_submits() == 1u) &&
                    SDevicePeerTestAccess::compute(owner).native_pending());
                if (kind == 1u) TEST_EXPECT(test, probe.prep.compute().cancel());
            }
            for (unsigned turn = 0u;
                !(probe.prep_failure_observed || probe.owner_failure_observed) && (turn < 5000u);
                ++turn) paced_turn(turn);
            const bool triggered = probe.compute_wake_triggered;
            TEST_EXPECT(test, triggered &&
                (probe.prep_failure_observed || probe.owner_failure_observed) &&
                !probe.expect_prep_failure && !probe.expect_owner_failure &&
                (probe.compute_posts[kind] == 1u) &&
                !((probe.prep_failure_observed ? probe.worker_progress.ready : probe.owner_progress.ready)) &&
                (compute_tests::peer_submits() <= 1u));
            if (held) compute_tests::peer_hold(false);
            modules::SExecutionNotification preparation;
            preparation.instance = { 8u };
            preparation.preparation = 92u;
            preparation.first = { 10u };
            probe.worker_event(modules::EExecutionEvent::prepare_shutdown, preparation);
            preparation.first = { 9u };
            probe.owner_event(modules::EExecutionEvent::prepare_shutdown, preparation);
            for (unsigned turn = 0u;
                ((probe.owner_progress.disposition != modules::EPreparationDisposition::complete) ||
                    (probe.worker_progress.disposition != modules::EPreparationDisposition::complete)) &&
                (turn < 5000u); ++turn) paced_turn(turn);
            SComputeReport discarded;
            TEST_EXPECT(test, (probe.owner_progress.disposition == modules::EPreparationDisposition::complete) &&
                (probe.worker_progress.disposition == modules::EPreparationDisposition::complete) &&
                !probe.prep.compute().take_result(discarded) &&
                !owner.pending() && !probe.prep.pending() &&
                !compute_tests::peer_live() && !pipeline_tests::live_native_children() &&
                (device_tests::destroyed_devices() == device_tests::created_devices()) &&
                (compute_tests::peer_submits() <= 1u));
            probe.owner_event(modules::EExecutionEvent::stop);
            probe.worker_event(modules::EExecutionEvent::stop);
            TEST_EXPECT(test, probe.owner_progress.work_complete && probe.worker_progress.work_complete);
            device_audit_dispatch = {};
            device_creation_dispatch = nullptr;
            return;
        }
        if (limits) SComputeTestAccess::limits(test, probe.prep.compute(), pipeline_result.resource, request);
        if (retained_map)
        {
            compute_tests::peer_partial_map();
            CComputePrep& compute = probe.prep.compute();
            TEST_EXPECT(test, compute.start(pipeline_result.resource, request) == EComputeOutcome::success);
            SComputeReport retained;
            bool terminal{};
            for (unsigned turn = 0u; !terminal && (turn < 100u); ++turn)
            {
                probe.turn();
                terminal = compute.take_result(retained);
            }
            TEST_EXPECT(test, terminal && (retained.outcome == EComputeOutcome::retained) &&
                (retained.first_call == EComputePrepCall::memory_map) &&
                (retained.first_native == VK_ERROR_MEMORY_MAP_FAILED) && !retained.cleanup_complete &&
                !compute.take_result(retained));
            TEST_EXPECT(test, compute.holds_device() &&
                (compute.start(pipeline_result.resource, request) == EComputeOutcome::busy));
            TEST_EXPECT(test, probe.prep.pipelines().withdraw(pipeline_result.resource) == EPipelineOutcome::success);
            for (unsigned turn = 0u; turn < 80u; ++turn) probe.turn();
            TEST_EXPECT(test, !owner.pipelines().pending() && owner.pipelines().unresolved_children() &&
                (compute_tests::peer_live() == 2u));
            TEST_EXPECT(test, !probe.compute_posts[static_cast<unsigned>(EComputeMessage::start)] &&
                !compute_tests::peer_submits());
            SDeviceRequest retire;
            retire.instance = request.instance;
            retire.device = request.device;
            TEST_EXPECT(test, probe.prep.devices().control(EControl::retire, retire) == EDeviceOutcome::success);
            for (unsigned turn = 0u; turn < 80u; ++turn) probe.turn();
            TEST_EXPECT(test, !SDevicePeerTestAccess::compute(owner).native_pending() &&
                SDevicePeerTestAccess::draining(owner) && SDevicePeerTestAccess::grant_exposed(owner) &&
                (compute_tests::peer_live() == 2u) && !device_tests::destroyed_devices());
            const int result = test.report("VulkanComputeRetainedMap");
            std::fflush(nullptr);
            std::_Exit(result ? result : 23);
        }
        if (retained_status)
        {
            compute_tests::peer_unknown_status();
            TEST_EXPECT(test, probe.prep.compute().start(pipeline_result.resource, request) ==
                EComputeOutcome::success);
            SComputeReport retained;
            bool terminal{};
            for (unsigned turn = 0u; !terminal && (turn < 5000u); ++turn)
            {
                paced_turn(turn);
                terminal = probe.prep.compute().take_result(retained);
            }
            for (unsigned turn = 0u; turn < 24u; ++turn) probe.turn();
            TEST_EXPECT(test, terminal && (retained.outcome == EComputeOutcome::retained) &&
                (retained.execution.outcome == EComputeOutcome::retained) &&
                (retained.execution.first_call == EComputeCall::fence_status) &&
                (retained.execution.submissions == 1u) && !retained.execution.completions &&
                !retained.execution.buffer_use_quiescent && !retained.execution.execution_cleanup_complete &&
                !retained.values_valid && !retained.checked && !retained.buffer_returned &&
                !retained.cleanup_complete &&
                (probe.compute_posts[static_cast<unsigned>(EComputeMessage::result_returned)] == 1u) &&
                SDevicePeerTestAccess::compute(owner).native_pending() &&
                probe.prep.compute().pending() && (compute_tests::peer_live() == 8u));
            probe.prep.close();
            owner.close();
            for (unsigned turn = 0u; turn < 24u; ++turn) probe.turn();
            TEST_EXPECT(test, !owner.retired({ { 71u }, { 9u }, { 10u } }) &&
                owner.pending() && probe.prep.pending() &&
                !device_tests::destroyed_devices() && vulkan_tests::driver().live);
            std::puts("Controlled unknown compute status: result backing returned, buffer/native/parents retained");
            const int result = test.report("VulkanComputeRetainedStatus");
            std::fflush(nullptr);
            std::_Exit(result ? result : 23);
        }
        std::uint64_t graphics_resource{};
        if (coexist)
        {
            SDeviceRequest graphics_request = request;
            graphics_request.purposes = k_purpose_graphics;
            const auto graphics_prepare = [&](const std::uint64_t correlation)
            {
                CBakedDocumentBlock backing;
                bundle::CBundleView view;
                shader::CCompileRequest compile;
                TEST_EXPECT(test, pipeline_tests::inputs(backing, view, compile));
                return probe.prep.pipelines().prepare(correlation, graphics_request, std::move(backing));
            };
            TEST_EXPECT(test, graphics_prepare(2u) == EPipelineOutcome::success);
            SPipelineResult graphics;
            bool complete{};
            for (unsigned turn = 0u; !complete && (turn < 2000u); ++turn)
            {
                probe.turn();
                complete = probe.prep.pipelines().take_result(graphics);
            }
            std::printf("Compute coexist graphics complete %u outcome %u accepted %u resource %llu\n",
                static_cast<unsigned>(complete), static_cast<unsigned>(graphics.outcome),
                static_cast<unsigned>(graphics.accepted), static_cast<unsigned long long>(graphics.resource));
            TEST_EXPECT(test, complete && (graphics.outcome == EPipelineOutcome::success) &&
                graphics.accepted && (graphics.kind == EPipelineKind::graphics_triangle) &&
                (graphics.resource != pipeline_result.resource));
            graphics_resource = graphics.resource;
            const SPipelineDescriptor* const compute_view = owner.pipelines().acquire(pipeline_result.resource);
            const SPipelineDescriptor* const graphics_view = owner.pipelines().acquire(graphics_resource);
            TEST_EXPECT(test, compute_view && graphics_view &&
                (compute_view->kind == EPipelineKind::compute_u32) &&
                (graphics_view->kind == EPipelineKind::graphics_triangle) &&
                (compute_view->resource == pipeline_result.resource) &&
                (graphics_view->resource == graphics_resource));
            if (compute_view) TEST_EXPECT(test, owner.pipelines().release(pipeline_result.resource));
            if (graphics_view) TEST_EXPECT(test, owner.pipelines().release(graphics_resource));
            TEST_EXPECT(test, graphics_prepare(3u) == EPipelineOutcome::busy);
            TEST_EXPECT(test, probe.prep.pipelines().withdraw(graphics_resource) == EPipelineOutcome::success);
            for (unsigned turn = 0u; (probe.prep.pipelines().status().occupied == 2u) &&
                (turn < 2000u); ++turn) probe.turn();
            TEST_EXPECT(test, !pipeline_tests::live_native_children() &&
                !probe.prep.pipelines().status().operation_pending);
            TEST_EXPECT(test, graphics_prepare(4u) == EPipelineOutcome::success);
            graphics = {};
            complete = false;
            for (unsigned turn = 0u; !complete && (turn < 2000u); ++turn)
            {
                probe.turn();
                complete = probe.prep.pipelines().take_result(graphics);
            }
            TEST_EXPECT(test, complete && graphics.accepted &&
                (graphics.outcome == EPipelineOutcome::success) &&
                (graphics.resource != graphics_resource) &&
                owner.pipelines().acquire(pipeline_result.resource));
            TEST_EXPECT(test, owner.pipelines().release(pipeline_result.resource));
            graphics_resource = graphics.resource;
            if (graphics_effect)
            {
                TEST_EXPECT(test, probe.prep.pipelines().withdraw(graphics_resource) == EPipelineOutcome::success);
                for (unsigned turn = 0u; pipeline_tests::live_native_children() &&
                    (turn < 2000u); ++turn) probe.turn();
                TEST_EXPECT(test, !pipeline_tests::live_native_children());
                const SPipelineDescriptor* const survivor = owner.pipelines().acquire(pipeline_result.resource);
                TEST_EXPECT(test, survivor && (survivor->kind == EPipelineKind::compute_u32));
                if (survivor) TEST_EXPECT(test, owner.pipelines().release(pipeline_result.resource));
                graphics_resource = 0u;
            }
        }
        if (owner_first || prep_first || worker_loss)
        {
            compute_tests::peer_hold(true);
            TEST_EXPECT(test, probe.prep.compute().start(pipeline_result.resource, request) ==
                EComputeOutcome::success);
            for (unsigned turn = 0u; (compute_tests::peer_submits() < 1u) && (turn < 5000u); ++turn) probe.turn();
            TEST_EXPECT(test, compute_tests::peer_submits() == 1u);
            modules::SExecutionNotification preparation;
            preparation.instance = { 8u };
            preparation.preparation = 89u;
            if (worker_loss)
            {
                probe.owner_event(modules::EExecutionEvent::stop);
                probe.owner_event(modules::EExecutionEvent::connection_closing, probe.owner_link());
                modules::SInvocation retired;
                retired.event = modules::EExecutionEvent::connection_retired;
                retired.notification = probe.owner_link();
                TEST_EXPECT(test, owner_worker.dispatch(retired, probe.owner_progress) == modules::EExecutionStatus::failed);
                TEST_EXPECT(test, !probe.owner_progress.work_complete && owner.pending() &&
                    SDevicePeerTestAccess::compute(owner).native_pending() && compute_tests::peer_live() &&
                    !device_tests::destroyed_devices() && vulkan_tests::driver().live);
                std::puts("Controlled compute peer retirement failed: unproved fence retained native and parents");
                const int result = test.report("VulkanComputeWorkerLossRetention");
                std::fflush(nullptr);
                std::_Exit(result ? result : 23);
            }
            preparation.first = { owner_first ? 9u : 10u };
            if (owner_first) probe.owner_event(modules::EExecutionEvent::prepare_shutdown, preparation);
            else probe.worker_event(modules::EExecutionEvent::prepare_shutdown, preparation);
            preparation.first = { owner_first ? 10u : 9u };
            if (owner_first) probe.worker_event(modules::EExecutionEvent::prepare_shutdown, preparation);
            else probe.owner_event(modules::EExecutionEvent::prepare_shutdown, preparation);
            for (unsigned turn = 0u; turn < 16u; ++turn) probe.turn();
            TEST_EXPECT(test, (probe.owner_progress.disposition == modules::EPreparationDisposition::pending) &&
                (probe.worker_progress.disposition == modules::EPreparationDisposition::pending) &&
                SDevicePeerTestAccess::compute(owner).native_pending() &&
                !device_tests::destroyed_devices());
            compute_tests::peer_hold(false);
            for (unsigned turn = 0u;
                ((probe.owner_progress.disposition != modules::EPreparationDisposition::complete) ||
                    (probe.worker_progress.disposition != modules::EPreparationDisposition::complete)) &&
                (turn < 5000u); ++turn) probe.turn();
            TEST_EXPECT(test, (probe.owner_progress.disposition == modules::EPreparationDisposition::complete) &&
                (probe.worker_progress.disposition == modules::EPreparationDisposition::complete) &&
                !compute_tests::peer_live() && !pipeline_tests::live_native_children() &&
                (device_tests::destroyed_devices() == device_tests::created_devices()));
            probe.owner_event(modules::EExecutionEvent::stop);
            probe.worker_event(modules::EExecutionEvent::stop);
            TEST_EXPECT(test, probe.owner_progress.work_complete && probe.worker_progress.work_complete);
            device_audit_dispatch = {};
            device_creation_dispatch = nullptr;
            return;
        }
        for (std::uint32_t ordinal = 1u;
            ordinal <= ((environment_effect || withdraw_held || worker_output ||
                cleanup_parent_hold) ?
                1u : 2u); ++ordinal)
        {
            if (((cancellation || mismatch_cancel || malformed_terminal) && (ordinal == 1u)) ||
                cleanup_parent_hold ||
                (busy_conflict && (ordinal == 2u)) ||
                environment_effect || withdraw_held)
                compute_tests::peer_hold(true);
            if (late_cancel && (ordinal == 1u))
                probe.compute_pressure[static_cast<unsigned>(EComputeMessage::result)] = 100000u;
            if (mismatch_cancel && (ordinal == 1u)) compute_tests::peer_mismatch(0u);
            if (publication && (ordinal == 1u))
                probe.compute_pressure[static_cast<unsigned>(EComputeMessage::start)] = 100000u;
            if (graphics_reserved && (ordinal == 1u))
                TEST_EXPECT(test, SDevicePeerTestAccess::reserve(owner, EPipelineKind::graphics_triangle));
            const EComputeOutcome started = probe.prep.compute().start(pipeline_result.resource, request);
            TEST_EXPECT(test, started == EComputeOutcome::success);
            if (started != EComputeOutcome::success) break;
            if (graphics_reserved && (ordinal == 1u))
            {
                SComputeReport rejected;
                bool delivered{};
                for (unsigned turn = 0u; !delivered && (turn < 5000u); ++turn)
                {
                    probe.turn();
                    delivered = probe.prep.compute().take_result(rejected);
                }
                std::printf("Graphics reservation busy delivered %u outcome %u execution %u resource %llu/%llu family %u submits %llu completes %llu quiescent %u cleanup %u values %u checked %u returned %u finished %u GPU submits %u reservation %u\n",
                    static_cast<unsigned>(delivered), static_cast<unsigned>(rejected.outcome),
                    static_cast<unsigned>(rejected.execution.outcome),
                    static_cast<unsigned long long>(rejected.execution.resource),
                    static_cast<unsigned long long>(pipeline_result.resource),
                    rejected.execution.family,
                    static_cast<unsigned long long>(rejected.execution.submissions),
                    static_cast<unsigned long long>(rejected.execution.completions),
                    rejected.execution.buffer_use_quiescent,
                    rejected.execution.execution_cleanup_complete, rejected.values_valid,
                    rejected.checked, rejected.buffer_returned, rejected.cleanup_complete,
                    compute_tests::peer_submits(),
                    static_cast<unsigned>(SDevicePeerTestAccess::workload(owner, EPipelineKind::graphics_triangle)));
                TEST_EXPECT(test, delivered && (rejected.outcome == EComputeOutcome::busy) &&
                    (rejected.execution.outcome == EComputeOutcome::busy) &&
                    !rejected.execution.resource &&
                    (rejected.execution.family == UINT32_MAX) &&
                    !rejected.execution.submissions && !rejected.execution.completions &&
                    rejected.execution.buffer_use_quiescent &&
                    rejected.execution.execution_cleanup_complete &&
                    !rejected.values_valid && !rejected.checked && rejected.buffer_returned &&
                    rejected.cleanup_complete && !compute_tests::peer_submits() &&
                    SDevicePeerTestAccess::workload(owner, EPipelineKind::graphics_triangle));
                SDevicePeerTestAccess::release(owner, EPipelineKind::graphics_triangle);
                for (unsigned turn = 0u; probe.prep.compute().pending() && (turn < 40u); ++turn) probe.turn();
                TEST_EXPECT(test, !probe.prep.compute().pending());
                continue;
            }
            if ((prerequisite || publication) && (ordinal == 1u))
            {
                if (publication)
                {
                    for (unsigned turn = 0u;
                        (probe.compute_pressure[static_cast<unsigned>(EComputeMessage::start)] == 100000u) &&
                        (turn < 5000u); ++turn) probe.turn();
                    TEST_EXPECT(test, (probe.compute_pressure[static_cast<unsigned>(EComputeMessage::start)] < 100000u) &&
                        !probe.compute_posts[static_cast<unsigned>(EComputeMessage::start)]);
                    probe.compute_pressure[static_cast<unsigned>(EComputeMessage::start)] = 0u;
                }
                TEST_EXPECT(test, probe.prep.compute().cancel());
            }
            if ((cancellation || mismatch_cancel) && (ordinal == 1u))
            {
                for (unsigned turn = 0u; (compute_tests::peer_submits() < 1u) && (turn < 5000u); ++turn) probe.turn();
                TEST_EXPECT(test, compute_tests::peer_submits() == 1u);
                TEST_EXPECT(test, probe.prep.compute().cancel());
                compute_tests::peer_hold(false);
            }
            if (late_cancel && (ordinal == 1u))
            {
                for (unsigned turn = 0u; (compute_tests::peer_submits() < 1u) &&
                    (turn < 5000u); ++turn) probe.turn();
                TEST_EXPECT(test, compute_tests::peer_submits() == 1u);
                for (unsigned turn = 0u; (probe.compute_pressure[static_cast<unsigned>(EComputeMessage::result)] == 100000u) &&
                    (turn < 5000u); ++turn) paced_turn(turn);
                TEST_EXPECT(test, (probe.compute_pressure[static_cast<unsigned>(EComputeMessage::result)] < 100000u) &&
                    !probe.compute_posts[static_cast<unsigned>(EComputeMessage::result)] &&
                    probe.prep.compute().reading());
                TEST_EXPECT(test, probe.prep.compute().cancel());
                probe.compute_pressure[static_cast<unsigned>(EComputeMessage::result)] = 0u;
            }
            if (environment_effect)
            {
                for (unsigned turn = 0u; (compute_tests::peer_submits() < 1u) &&
                    (turn < 5000u); ++turn) probe.turn();
                TEST_EXPECT(test, (compute_tests::peer_submits() == 1u) &&
                    SDevicePeerTestAccess::compute(owner).native_pending());
                probe.baseline_fixture = probe.captured_platform = true;
                CBaseline& baseline = probe.prep.baseline();
                TEST_EXPECT(test, baseline.configure(CStringView{ "state:/controlled-baseline.bsd" }));
                for (std::uint64_t revision = 1u; revision <= 2u; ++revision)
                {
                    if (revision == 2u) controlled_driver_version(23u);
                    TEST_EXPECT(test, baseline.check({ revision, {}, EDisplayMode::current }) == EAuditOutcome::success);
                    if (mixed_unstored && (revision == 2u))
                    {
                        for (unsigned step = 0u; (SBaselineTestAccess::phase(baseline) != 10u) &&
                            (step < 20000u); ++step) probe.turn();
                        TEST_EXPECT(test, SBaselineTestAccess::limit_comparison(baseline));
                    }
                    SBaselineResult result;
                    TEST_EXPECT(test, finish_baseline(probe, result) && result.cleanup_complete);
                    TEST_EXPECT(test, result.adopted == (!mixed_unstored || (revision == 1u)));
                    TEST_EXPECT(test, SDevicePeerTestAccess::compute(owner).native_pending() &&
                        (owner.pipelines().current(EPipelineKind::compute_u32) == pipeline_result.resource));
                }
                compute_tests::peer_hold(false);
            }
            if (withdraw_held)
            {
                for (unsigned turn = 0u; (compute_tests::peer_submits() < 1u) &&
                    (turn < 5000u); ++turn) probe.turn();
                TEST_EXPECT(test, (compute_tests::peer_submits() == 1u) &&
                    SDevicePeerTestAccess::compute(owner).native_pending() &&
                    (compute_tests::peer_live() == 8u));
                TEST_EXPECT(test, probe.prep.pipelines().withdraw(pipeline_result.resource) ==
                    EPipelineOutcome::success);
                for (unsigned turn = 0u; turn < 24u; ++turn) probe.turn();
                TEST_EXPECT(test, probe.prep.pipelines().pending() && owner.pipelines().pending() &&
                    probe.prep.compute().pending() && SDevicePeerTestAccess::compute(owner).native_pending() &&
                    (compute_tests::peer_live() == 8u) &&
                    !device_tests::destroyed_devices() && vulkan_tests::driver().live);
                compute_tests::peer_hold(false);
            }
            if (foreign && (ordinal == (worker_guards ? 2u : 1u)))
            {
                SComputeMessage impostor;
                impostor.kind = EComputeMessage::result;
                impostor.instance = request.instance;
                impostor.device = request.device;
                impostor.operation = ordinal;
                impostor.outcome = static_cast<std::uint32_t>(EComputeOutcome::busy);
                SComputeExecutionResult forged;
                forged.instance = request.instance;
                forged.device = request.device;
                forged.operation = ordinal;
                forged.buffer_grant = ordinal;
                forged.outcome = EComputeOutcome::busy;
                forged.buffer_use_quiescent = 1u;
                forged.execution_cleanup_complete = 1u;
                impostor.descriptor = &forged;
                impostor.descriptor_size = sizeof(forged);
                TEST_EXPECT(test, !probe.prep.compute().receive(threading::make_pod_message(999, impostor)));
                const std::int32_t actual_slot = SComputeTestAccess::slot(probe.prep.compute());
                impostor.descriptor = reinterpret_cast<const void*>(std::uintptr_t{ 1u });
                ++impostor.instance;
                TEST_EXPECT(test, !probe.prep.compute().receive(
                    threading::make_pod_message(actual_slot, impostor)));
                --impostor.instance;
                ++impostor.device;
                TEST_EXPECT(test, !probe.prep.compute().receive(
                    threading::make_pod_message(actual_slot, impostor)));
                --impostor.device;
                ++impostor.operation;
                TEST_EXPECT(test, !probe.prep.compute().receive(
                    threading::make_pod_message(actual_slot, impostor)));
            }
            if (malformed_terminal && (ordinal == 1u))
            {
                for (unsigned turn = 0u; !probe.prep.compute().reading() && (turn < 5000u); ++turn) probe.turn();
                for (unsigned turn = 0u; (compute_tests::peer_submits() < 1u) && (turn < 5000u); ++turn) probe.turn();
                TEST_EXPECT(test, probe.prep.compute().reading() &&
                    SDevicePeerTestAccess::compute(owner).native_pending() &&
                    (compute_tests::peer_submits() == 1u));
                const SComputeStart start = SComputeTestAccess::start(probe.prep.compute());
                SComputeMessage tuple = SComputeTestAccess::tuple(probe.prep.compute());
                tuple.kind = EComputeMessage::result;
                tuple.outcome = static_cast<std::uint32_t>(EComputeOutcome::success);
                SComputeExecutionResult invalid;
                invalid.instance = tuple.instance;
                invalid.device = tuple.device;
                invalid.operation = tuple.operation;
                invalid.resource = start.resource;
                invalid.buffer_grant = start.buffer_grant;
                invalid.outcome = EComputeOutcome::success;
                invalid.family = 0u;
                invalid.buffer_use_quiescent = invalid.execution_cleanup_complete = 1u;
                tuple.descriptor = &invalid;
                tuple.descriptor_size = sizeof(invalid);
                const std::int32_t slot = SComputeTestAccess::slot(probe.prep.compute());
                for (unsigned altered = 0u; altered < 12u; ++altered)
                {
                    invalid.submissions = invalid.completions = 1u;
                    invalid.first_call = EComputeCall::none;
                    invalid.first_native = VK_SUCCESS;
                    invalid.cleanup_call = EComputeCall::none;
                    invalid.cleanup_native = VK_SUCCESS;
                    invalid.buffer_use_quiescent = invalid.execution_cleanup_complete = 1u;
                    invalid.outcome = EComputeOutcome::success;
                    invalid.family = 0u;
                    if (altered == 0u) invalid.submissions = invalid.completions = 0u;
                    else if (altered == 1u)
                    {
                        invalid.first_call = EComputeCall::submit;
                        invalid.first_native = VK_ERROR_OUT_OF_HOST_MEMORY;
                    }
                    else if (altered == 2u) invalid.execution_cleanup_complete = 0u;
                    else if (altered == 3u)
                    {
                        invalid.outcome = EComputeOutcome::busy;
                        tuple.outcome = static_cast<std::uint32_t>(EComputeOutcome::busy);
                    }
                    else if (altered == 4u) invalid.completions = 0u;
                    else if (altered == 5u)
                    {
                        invalid.cleanup_call = EComputeCall::command_destroy;
                        invalid.cleanup_native = VK_ERROR_OUT_OF_HOST_MEMORY;
                    }
                    else if (altered == 6u)
                    {
                        invalid.outcome = EComputeOutcome::stale;
                        tuple.outcome = static_cast<std::uint32_t>(EComputeOutcome::stale);
                    }
                    else if (altered == 7u)
                    {
                        invalid.outcome = EComputeOutcome::cancelled;
                        tuple.outcome = static_cast<std::uint32_t>(EComputeOutcome::cancelled);
                        invalid.completions = 0u;
                    }
                    else if (altered == 8u)
                    {
                        invalid.outcome = EComputeOutcome::native_failed;
                        tuple.outcome = static_cast<std::uint32_t>(EComputeOutcome::native_failed);
                    }
                    else if (altered == 9u)
                    {
                        invalid.outcome = EComputeOutcome::native_failed;
                        tuple.outcome = static_cast<std::uint32_t>(EComputeOutcome::native_failed);
                        invalid.first_call = EComputeCall::submit;
                        invalid.first_native = VK_ERROR_OUT_OF_HOST_MEMORY;
                        invalid.completions = 0u;
                    }
                    else if (altered == 10u)
                    {
                        invalid.outcome = EComputeOutcome::device_lost;
                        tuple.outcome = static_cast<std::uint32_t>(EComputeOutcome::device_lost);
                        invalid.first_call = EComputeCall::submit;
                        invalid.first_native = VK_ERROR_DEVICE_LOST;
                    }
                    else invalid.family = UINT32_MAX;
                    TEST_EXPECT(test, !probe.prep.compute().receive(threading::make_pod_message(slot, tuple)) &&
                        probe.prep.compute().reading() &&
                        SDevicePeerTestAccess::compute(owner).native_pending() &&
                        (compute_tests::peer_submits() == 1u));
                    tuple.outcome = static_cast<std::uint32_t>(EComputeOutcome::success);
                }
                compute_tests::peer_hold(false);
            }
            if (busy_conflict && (ordinal == 2u))
            {
                for (unsigned turn = 0u; (compute_tests::peer_submits() < 2u) &&
                    (turn < 5000u); ++turn) probe.turn();
                TEST_EXPECT(test, (compute_tests::peer_submits() == 2u) &&
                    SDevicePeerTestAccess::compute(owner).native_pending());
                SComputeMessage conflict;
                conflict.kind = EComputeMessage::start;
                conflict.instance = request.instance;
                conflict.device = request.device;
                conflict.operation = 3u;
                conflict.descriptor = reinterpret_cast<const void*>(std::uintptr_t{ 1u });
                conflict.descriptor_size = sizeof(SComputeStart);
                TEST_EXPECT(test, owner.receive(threading::make_pod_message(100, conflict), false));
                TEST_EXPECT(test, SDevicePeerTestAccess::compute(owner).service(probe.owner_communication, { 71u }));
                TEST_EXPECT(test, probe.replies.size() == 1u);
                if (probe.replies.size() == 1u)
                {
                    SComputeMessage rejection;
                    TEST_EXPECT(test, (probe.replies[0].query_async_slot() == 100) &&
                        probe.replies[0].copy_payload_to(rejection) && (rejection.kind == EComputeMessage::result) &&
                        (rejection.outcome == static_cast<std::uint32_t>(EComputeOutcome::busy)));
                    const SComputeExecutionResult* const report =
                        static_cast<const SComputeExecutionResult*>(rejection.descriptor);
                    TEST_EXPECT(test, report && report->valid() && (report->outcome == EComputeOutcome::busy) &&
                        !report->resource && (report->family == UINT32_MAX) &&
                        !report->submissions && !report->completions && report->buffer_use_quiescent &&
                        report->execution_cleanup_complete);
                    probe.replies.clear();
                    conflict.kind = EComputeMessage::result_returned;
                    conflict.descriptor = nullptr;
                    conflict.descriptor_size = 0u;
                    TEST_EXPECT(test, owner.receive(threading::make_pod_message(100, conflict), false));
                }
                TEST_EXPECT(test, (compute_tests::peer_submits() == 2u) &&
                    SDevicePeerTestAccess::compute(owner).native_pending());
                compute_tests::peer_hold(false);
            }
            if (unconsumed && (ordinal == 1u))
            {
                for (unsigned turn = 0u; (compute_tests::peer_submits() < 1u) && (turn < 5000u); ++turn) probe.turn();
                for (unsigned turn = 0u; turn < 100u; ++turn) probe.turn();
                TEST_EXPECT(test, probe.prep.compute().start(pipeline_result.resource, request) == EComputeOutcome::busy);
            }
            if (worker_output)
            {
                for (unsigned turn = 0u;
                    (worker_late ?
                        (probe.compute_pressure[static_cast<unsigned>(EComputeMessage::result)] == 100000u) :
                        !SComputeTestAccess::result_ready(probe.prep.compute())) &&
                    (turn < 5000u); ++turn) paced_turn(turn);
                TEST_EXPECT(test, (worker_late ?
                    (probe.compute_pressure[static_cast<unsigned>(EComputeMessage::result)] < 100000u) :
                    SComputeTestAccess::result_ready(probe.prep.compute())) &&
                    (compute_tests::peer_submits() == 1u) &&
                    (worker_late || ((probe.compute_result_copy.submissions == 1u) &&
                        (probe.compute_result_copy.completions == 1u) &&
                        probe.compute_result_copy.buffer_use_quiescent &&
                        probe.compute_result_copy.execution_cleanup_complete)) &&
                    !probe.compute_posts[static_cast<unsigned>(EComputeMessage::result_returned)]);
                SBaselineTestAccess::compute_fixture(probe.prep, pipeline_result.resource);
                probe.fixture_reply_busy = 100000u;
                modules::SExecutionNotification preparation;
                preparation.instance = { 8u };
                preparation.preparation = 90u;
                const bool owner_first = worker_output_owner || worker_late_owner;
                preparation.first = { owner_first ? 9u : 10u };
                if (owner_first) probe.owner_event(modules::EExecutionEvent::prepare_shutdown, preparation);
                else probe.worker_event(modules::EExecutionEvent::prepare_shutdown, preparation);
                preparation.first = { owner_first ? 10u : 9u };
                if (owner_first) probe.worker_event(modules::EExecutionEvent::prepare_shutdown, preparation);
                else probe.owner_event(modules::EExecutionEvent::prepare_shutdown, preparation);
                for (unsigned turn = 0u; turn < 16u; ++turn) probe.turn();
                TEST_EXPECT(test, probe.owner_progress.disposition == modules::EPreparationDisposition::pending);
                TEST_EXPECT(test, probe.worker_progress.disposition == modules::EPreparationDisposition::pending);
                if (worker_late)
                {
                    TEST_EXPECT(test, !probe.compute_posts[static_cast<unsigned>(EComputeMessage::result)] &&
                        (probe.compute_pressure[static_cast<unsigned>(EComputeMessage::result)] < 100000u) &&
                        !probe.compute_posts[static_cast<unsigned>(EComputeMessage::result_returned)]);
                    probe.compute_pressure[static_cast<unsigned>(EComputeMessage::result)] = 0u;
                    for (unsigned turn = 0u;
                        !probe.compute_posts[static_cast<unsigned>(EComputeMessage::result_returned)] &&
                        (turn < 5000u); ++turn) paced_turn(turn);
                }
                TEST_EXPECT(test,
                    (probe.compute_pressure[static_cast<unsigned>(EComputeMessage::result_returned)] > 0u) &&
                    (probe.compute_pressure[static_cast<unsigned>(EComputeMessage::result_returned)] < 100000u));
                TEST_EXPECT(test, probe.fixture_reply_attempts && !probe.fixture_reply_posts &&
                    (probe.fixture_reply_busy > 0u) && (probe.fixture_reply_busy < 100000u));
                probe.compute_pressure[static_cast<unsigned>(EComputeMessage::result_returned)] = 0u;
                probe.fixture_reply_busy = 0u;
                for (unsigned turn = 0u;
                    ((probe.owner_progress.disposition != modules::EPreparationDisposition::complete) ||
                        (probe.worker_progress.disposition != modules::EPreparationDisposition::complete)) &&
                    (turn < 5000u); ++turn) probe.turn();
                SComputeReport discarded;
                TEST_EXPECT(test, !probe.prep.compute().take_result(discarded) &&
                    (probe.owner_progress.disposition == modules::EPreparationDisposition::complete) &&
                    (probe.worker_progress.disposition == modules::EPreparationDisposition::complete) &&
                    (probe.compute_posts[static_cast<unsigned>(EComputeMessage::result_returned)] == 1u) &&
                    (probe.fixture_reply_posts == 1u) &&
                    !compute_tests::peer_live() && !pipeline_tests::live_native_children() &&
                    (device_tests::destroyed_devices() == device_tests::created_devices()));
                probe.owner_event(modules::EExecutionEvent::stop);
                probe.worker_event(modules::EExecutionEvent::stop);
                TEST_EXPECT(test, probe.owner_progress.work_complete && probe.worker_progress.work_complete);
                device_audit_dispatch = {};
                device_creation_dispatch = nullptr;
                return;
            }
            if (cleanup_parent_hold)
            {
                for (unsigned turn = 0u; (compute_tests::peer_submits() < 1u) && (turn < 5000u); ++turn) probe.turn();
                TEST_EXPECT(test, (compute_tests::peer_submits() == 1u) &&
                    SDevicePeerTestAccess::compute(owner).native_pending());
                compute_tests::peer_hold(false);
                for (unsigned turn = 0u;
                    !probe.compute_posts[static_cast<unsigned>(EComputeMessage::result)] &&
                    (turn < 5000u); ++turn) paced_turn(turn);
                TEST_EXPECT(test, (probe.compute_posts[static_cast<unsigned>(EComputeMessage::result)] == 1u) &&
                    !probe.replies.empty() && (SComputeTestAccess::buffer_step(probe.prep.compute()) == 10u));
                if (!probe.replies.empty())
                {
                    const threading::CErasedPodMsg terminal = probe.replies.front();
                    probe.replies.erase(probe.replies.begin());
                    TEST_EXPECT(test, probe.prep.compute().receive(terminal) &&
                        SComputeTestAccess::cleanup(probe.prep.compute()) &&
                        (SComputeTestAccess::buffer_step(probe.prep.compute()) == 11u));
                }
                probe.prep.close();
                owner.close();
                for (unsigned stage = 11u; stage <= 15u; ++stage)
                {
                    TEST_EXPECT(test, (SComputeTestAccess::buffer_step(probe.prep.compute()) == stage) &&
                        SDevicePeerTestAccess::live(owner) && !device_tests::destroyed_devices() &&
                        probe.prep.compute().pending() && probe.prep.pending());
                    probe.turn();
                }
                const SComputeReport& held = SComputeTestAccess::report(probe.prep.compute());
                TEST_EXPECT(test, (SComputeTestAccess::buffer_step(probe.prep.compute()) == 16u) &&
                    (held.outcome == EComputeOutcome::cancelled) && (held.checked == 256u) &&
                    held.values_valid && held.verification_passed && held.buffer_returned &&
                    (compute_tests::peer_submits() == 1u));
                for (std::uint32_t i = 0u; i < 256u; ++i)
                    TEST_EXPECT(test, held.values[i] == (3u * i) + 7u);
                for (unsigned turn = 0u; (owner.pending() || probe.prep.pending()) &&
                    (turn < 2000u); ++turn) probe.turn();
                TEST_EXPECT(test, !owner.pending() && !probe.prep.pending() &&
                    !compute_tests::peer_live() && !pipeline_tests::live_native_children() &&
                    !vulkan_tests::driver().live &&
                    (device_tests::destroyed_devices() == device_tests::created_devices()));
                device_audit_dispatch = {};
                device_creation_dispatch = nullptr;
                return;
            }
            if (cleanup_cancel && (ordinal == 1u))
            {
                for (unsigned turn = 0u; !SComputeTestAccess::cleanup(probe.prep.compute()) &&
                    (turn < 5000u); ++turn) paced_turn(turn);
                TEST_EXPECT(test, SComputeTestAccess::cleanup(probe.prep.compute()) &&
                    (compute_tests::peer_submits() == 1u));
                probe.compute_pressure[static_cast<unsigned>(EComputeMessage::result_returned)] = 2u;
                TEST_EXPECT(test, probe.prep.compute().cancel());
            }
            SComputeReport report;
            bool complete{};
            for (unsigned turn = 0u; !complete && (turn < 5000u); ++turn)
            {
                paced_turn(turn);
                complete = probe.prep.compute().take_result(report);
            }
            std::printf("Compute peer ordinal %u complete %u outcome %u execution %u prep_call %u native_call %u submits %llu completes %llu checked %u mismatch %u\n",
                ordinal, static_cast<unsigned>(complete), static_cast<unsigned>(report.outcome),
                static_cast<unsigned>(report.execution.outcome), static_cast<unsigned>(report.first_call),
                static_cast<unsigned>(report.execution.first_call),
                static_cast<unsigned long long>(report.execution.submissions),
                static_cast<unsigned long long>(report.execution.completions), report.checked, report.mismatches);
            const EComputeOutcome expected = ((cancellation || late_cancel || cleanup_cancel || mismatch_cancel ||
                prerequisite || publication) && (ordinal == 1u)) ?
                EComputeOutcome::cancelled : EComputeOutcome::success;
            const bool unsubmitted = (prerequisite || publication) && (ordinal == 1u);
            const bool mismatch = mismatch_cancel && (ordinal == 1u);
            TEST_EXPECT(test, complete && (report.operation == ordinal) &&
                (report.outcome == expected) &&
                (report.execution.outcome == (unsubmitted ? EComputeOutcome::not_pending :
                    ((late_cancel || cleanup_cancel) && (ordinal == 1u) ? EComputeOutcome::success : expected))) &&
                (report.execution.submissions == static_cast<std::uint32_t>(!unsubmitted)) &&
                (report.execution.completions == static_cast<std::uint32_t>(!unsubmitted)) &&
                (!report.execution.submissions || (report.execution.buffer_use_quiescent &&
                    report.execution.execution_cleanup_complete)) &&
                (report.values_valid == static_cast<std::uint32_t>(!unsubmitted)) &&
                (report.checked == (unsubmitted ? 0u : 256u)) &&
                (report.mismatches == static_cast<std::uint32_t>(mismatch)) &&
                (report.first_mismatch == (mismatch ? 0u : UINT32_MAX)) && report.cleanup_complete &&
                (unsubmitted || report.buffer_returned) &&
                (report.cancelled == static_cast<std::uint32_t>(expected == EComputeOutcome::cancelled)));
            if (!complete || (report.outcome != expected))
            {
                break;
            }
            for (std::uint32_t i = 0u; !unsubmitted && (i < 256u); ++i)
            {
                TEST_EXPECT(test, report.values[i] == (((3u * i) + 7u) ^ static_cast<std::uint32_t>(mismatch && !i)));
            }
            if (mismatch) compute_tests::peer_mismatch(UINT32_MAX);
            for (unsigned turn = 0u; probe.prep.compute().pending() && (turn < 40u); ++turn) probe.turn();
            TEST_EXPECT(test, !probe.prep.compute().pending());
            if (duplicate && (ordinal == (worker_guards ? 2u : 1u)))
            {
                for (unsigned turn = 0u; SDevicePeerTestAccess::compute(owner).pending() &&
                    (turn < 40u); ++turn) probe.turn();
                TEST_EXPECT(test, !SDevicePeerTestAccess::compute(owner).pending());
                SComputeMessage copied = probe.compute_result_message;
                copied.descriptor = &probe.compute_result_copy;
                TEST_EXPECT(test, probe.prep.compute().receive(
                    threading::make_pod_message(probe.compute_result_slot, copied)));
                copied.kind = EComputeMessage::result_returned;
                copied.descriptor = nullptr;
                copied.descriptor_size = 0u;
                copied.outcome = 0u;
                TEST_EXPECT(test, owner.receive(threading::make_pod_message(probe.compute_result_slot, copied), false));
                TEST_EXPECT(test, !SDevicePeerTestAccess::compute(owner).pending() &&
                    !probe.prep.compute().pending() && (compute_tests::peer_submits() == 1u));
            }
            if (replace_compute && (ordinal == 1u))
            {
                const std::uint64_t prior = pipeline_result.resource;
                TEST_EXPECT(test, probe.prep.pipelines().withdraw(prior) == EPipelineOutcome::success);
                for (unsigned turn = 0u; (probe.prep.pipelines().status().occupied == 2u) && (turn < 2000u); ++turn) probe.turn();
                TEST_EXPECT(test, !compute_tests::peer_live() &&
                    (probe.prep.pipelines().status().occupied == 1u) &&
                    owner.pipelines().acquire(graphics_resource));
                TEST_EXPECT(test, owner.pipelines().release(graphics_resource));
                CBakedDocumentBlock backing;
                bundle::CBundleView sources;
                shader::CCompileRequest compilation;
                TEST_EXPECT(test, pipeline_tests::compute_inputs(backing, sources, compilation));
                TEST_EXPECT(test, probe.prep.pipelines().prepare(5u, request, std::move(backing),
                    EPipelineKind::compute_u32) == EPipelineOutcome::success);
                SPipelineResult fresh;
                bool complete{};
                for (unsigned turn = 0u; !complete && (turn < 2000u); ++turn)
                {
                    probe.turn();
                    complete = probe.prep.pipelines().take_result(fresh);
                }
                TEST_EXPECT(test, complete && fresh.accepted &&
                    (fresh.outcome == EPipelineOutcome::success) &&
                    (fresh.kind == EPipelineKind::compute_u32) && (fresh.resource != prior) &&
                    (probe.prep.pipelines().status().occupied == 2u) &&
                    owner.pipelines().acquire(graphics_resource));
                TEST_EXPECT(test, owner.pipelines().release(graphics_resource));
                pipeline_result.resource = fresh.resource;
            }
        }
        if (environment_restart)
        {
            const std::uint64_t stale_resource = pipeline_result.resource;
            TEST_EXPECT(test, probe.prep.pipelines().withdraw(stale_resource) == EPipelineOutcome::success);
            for (unsigned turn = 0u;
                (owner.pipelines().pending() || probe.prep.pipelines().pending()) && (turn < 2000u);
                ++turn) probe.turn();
            TEST_EXPECT(test, !owner.pipelines().pending() && !probe.prep.pipelines().pending() &&
                (probe.prep.compute().start(stale_resource, request) == EComputeOutcome::needs_prepare));
            SDeviceRequest cached = request;
            cached.selection = EDeviceSelection::current;
            TEST_EXPECT(test, probe.prep.compute().start(stale_resource, cached) ==
                EComputeOutcome::invalid_request);
            SComputeMessage old_result = probe.compute_result_message;
            old_result.descriptor = &probe.compute_result_copy;
            old_result.descriptor_size = sizeof(probe.compute_result_copy);
            TEST_EXPECT(test, probe.prep.compute().receive(
                threading::make_pod_message(probe.compute_result_slot, old_result)));
            ++old_result.device;
            TEST_EXPECT(test, !probe.prep.compute().receive(
                threading::make_pod_message(probe.compute_result_slot, old_result)));
            --old_result.device;
            TEST_EXPECT(test, !probe.prep.compute().receive(
                threading::make_pod_message((probe.compute_result_slot + 1), old_result)));
            CBakedDocumentBlock backing;
            bundle::CBundleView sources;
            shader::CCompileRequest compilation;
            TEST_EXPECT(test, pipeline_tests::compute_inputs(backing, sources, compilation));
            TEST_EXPECT(test, probe.prep.pipelines().prepare(5u, request, std::move(backing),
                EPipelineKind::compute_u32) == EPipelineOutcome::success);
            SPipelineResult fresh;
            bool complete{};
            for (unsigned turn = 0u; !complete && (turn < 2000u); ++turn)
            {
                probe.turn();
                complete = probe.prep.pipelines().take_result(fresh);
            }
            TEST_EXPECT(test, complete && fresh.accepted && (fresh.outcome == EPipelineOutcome::success) &&
                (fresh.kind == EPipelineKind::compute_u32) && (fresh.resource != stale_resource));
            pipeline_result.resource = fresh.resource;
            TEST_EXPECT(test, probe.prep.compute().start(fresh.resource, request) == EComputeOutcome::success);
            SComputeMessage stale = old_result;
            ++stale.instance;
            TEST_EXPECT(test, !probe.prep.compute().receive(
                threading::make_pod_message(probe.compute_result_slot, stale)) &&
                probe.prep.compute().pending());
            --stale.instance;
            ++stale.operation;
            TEST_EXPECT(test, !probe.prep.compute().receive(
                threading::make_pod_message(probe.compute_result_slot, stale)) &&
                probe.prep.compute().pending());
            TEST_EXPECT(test, probe.prep.compute().receive(
                threading::make_pod_message(probe.compute_result_slot, old_result)) &&
                probe.prep.compute().pending());
            SComputeReport restarted;
            bool delivered{};
            for (unsigned turn = 0u; !delivered && (turn < 5000u); ++turn)
            {
                paced_turn(turn);
                delivered = probe.prep.compute().take_result(restarted);
            }
            TEST_EXPECT(test, delivered && (restarted.operation == 2u) &&
                (restarted.resource == fresh.resource) && (restarted.outcome == EComputeOutcome::success) &&
                (restarted.execution.submissions == 1u) && (restarted.execution.completions == 1u) &&
                restarted.values_valid && (restarted.checked == 256u) && !restarted.mismatches &&
                restarted.cleanup_complete && restarted.buffer_returned);
            for (std::uint32_t i = 0u; delivered && (i < 256u); ++i)
            {
                TEST_EXPECT(test, restarted.values[i] == (3u * i) + 7u);
            }
            for (unsigned turn = 0u; probe.prep.compute().pending() && (turn < 40u); ++turn) probe.turn();
            TEST_EXPECT(test, !probe.prep.compute().pending());
        }
        TEST_EXPECT(test, compute_tests::peer_submits() ==
            ((prerequisite || publication || environment_effect || withdraw_held || graphics_reserved) ?
                (environment_restart ? 2u : 1u) : 2u));
        if (pressure)
        {
            TEST_EXPECT(test, !probe.compute_pressure[static_cast<unsigned>(EComputeMessage::start)] &&
                !probe.compute_pressure[static_cast<unsigned>(EComputeMessage::result)] &&
                !probe.compute_pressure[static_cast<unsigned>(EComputeMessage::result_returned)]);
        }
        if (wake_case)
        {
            TEST_EXPECT(test, probe.compute_wake_triggered &&
                (probe.prep_failure_observed || probe.owner_failure_observed) &&
                !probe.expect_prep_failure && !probe.expect_owner_failure &&
                (probe.compute_posts[static_cast<unsigned>(EComputeMessage::start)] == 2u) &&
                (probe.compute_posts[static_cast<unsigned>(EComputeMessage::cancel)] ==
                    static_cast<unsigned>(cancellation)) &&
                (probe.compute_posts[static_cast<unsigned>(EComputeMessage::result)] == 2u) &&
                (probe.compute_posts[static_cast<unsigned>(EComputeMessage::result_returned)] == 2u));
        }
        if (!withdraw_held)
            TEST_EXPECT(test, probe.prep.pipelines().withdraw(pipeline_result.resource) == EPipelineOutcome::success);
        if (graphics_resource)
        {
            for (unsigned turn = 0u; (compute_tests::peer_live() > 0u) &&
                (turn < 2000u); ++turn) probe.turn();
            TEST_EXPECT(test, probe.prep.pipelines().withdraw(graphics_resource) == EPipelineOutcome::success);
        }
        for (unsigned turn = 0u; (owner.pipelines().pending() || probe.prep.pipelines().pending()) &&
            (turn < 80u); ++turn) probe.turn();
        TEST_EXPECT(test, !owner.pipelines().pending() && !probe.prep.pipelines().pending() &&
            !compute_tests::peer_live() && !pipeline_tests::live_native_children());
    }
    if (worker_guards)
    {
        modules::SExecutionNotification preparation;
        preparation.instance = { 8u };
        preparation.preparation = 91u;
        preparation.first = { worker_guard_owner ? 9u : 10u };
        if (worker_guard_owner) probe.owner_event(modules::EExecutionEvent::prepare_shutdown, preparation);
        else probe.worker_event(modules::EExecutionEvent::prepare_shutdown, preparation);
        preparation.first = { worker_guard_owner ? 10u : 9u };
        if (worker_guard_owner) probe.worker_event(modules::EExecutionEvent::prepare_shutdown, preparation);
        else probe.owner_event(modules::EExecutionEvent::prepare_shutdown, preparation);
        for (unsigned turn = 0u;
            ((probe.owner_progress.disposition != modules::EPreparationDisposition::complete) ||
                (probe.worker_progress.disposition != modules::EPreparationDisposition::complete)) &&
            (turn < 5000u); ++turn) probe.turn();
        TEST_EXPECT(test, (probe.owner_progress.disposition == modules::EPreparationDisposition::complete) &&
            (probe.worker_progress.disposition == modules::EPreparationDisposition::complete) &&
            !owner.pending() && !probe.prep.pending() && !compute_tests::peer_live() &&
            !pipeline_tests::live_native_children() &&
            (device_tests::destroyed_devices() == device_tests::created_devices()));
        probe.owner_event(modules::EExecutionEvent::stop);
        probe.worker_event(modules::EExecutionEvent::stop);
        TEST_EXPECT(test, probe.owner_progress.work_complete && probe.worker_progress.work_complete);
        device_audit_dispatch = {};
        device_creation_dispatch = nullptr;
        return;
    }
    probe.prep.close();
    owner.close();
    for (unsigned turn = 0u; (owner.pending() || probe.prep.pending()) && (turn < 200u); ++turn) probe.turn();
    TEST_EXPECT(test, !owner.pending() && !probe.prep.pending() && !vulkan_tests::driver().live &&
        (device_tests::destroyed_devices() == device_tests::created_devices()));
    device_audit_dispatch = {};
    device_creation_dispatch = nullptr;
}

void device_peer_cases(tests::TTestContext& test, const char* const scenario)
{
    const bool reuse = std::strcmp(scenario, "device-peer-reuse") == 0;
    const bool failure = std::strcmp(scenario, "device-peer-failure") == 0;
    const bool selection_loss = std::strcmp(scenario, "device-peer-selection-loss") == 0;
    const bool result_loss = std::strcmp(scenario, "device-peer-result-loss") == 0;
    const bool busy_cancel = std::strcmp(scenario, "device-peer-busy-cancel") == 0;
    const bool busy_late_cancel = std::strcmp(scenario, "device-peer-busy-late-cancel") == 0;
    const bool grant_loss = std::strcmp(scenario, "device-peer-grant-loss") == 0;
    const bool wake_loss = std::strcmp(scenario, "device-peer-wake-loss") == 0;
    const bool held_loss = std::strcmp(scenario, "device-peer-held-loss") == 0;
    const bool return_busy = std::strcmp(scenario, "device-peer-return-busy") == 0;
    const bool pre_cancel = std::strcmp(scenario, "device-peer-cancel-before") == 0;
    const bool post_cancel = std::strcmp(scenario, "device-peer-cancel-after") == 0;
    const bool created_cancel = std::strcmp(scenario, "device-peer-cancel-created") == 0;
    const bool preflight_failure = std::strcmp(scenario, "device-peer-preflight-failure") == 0;
    const bool stale = std::strcmp(scenario, "device-peer-stale") == 0;
    const bool owner_first = (std::strcmp(scenario, "device-worker-owner-first") == 0) ||
        (std::strcmp(scenario, "selection-worker-owner-first") == 0);
    const bool prep_first = (std::strcmp(scenario, "device-worker-prep-first") == 0) ||
        (std::strcmp(scenario, "selection-worker-prep-first") == 0);
    const bool worker_selection = std::strncmp(scenario, "selection-worker-", 17u) == 0;
    SProbe probe{ test };
    device_audit_dispatch = controlled_setup();
    device_creation_dispatch = device_tests::controlled_dispatch(test);
    vulkan_tests::driver() = {};
    vulkan_tests::driver().supplementary = &device_supplement;
    const SLoader loader = vulkan_tests::loader();
    COwnerPeer direct_owner{ loader, probe.owner_communication };
    rendering::SWorkerConfiguration owner_configuration{ { 8u }, thread_ids::rendering };
    modules::SExecutionContext owner_context = probe.context;
    owner_context.endpoint = { 9u };
    owner_context.address = system_ids::ops::make_system_id(module_ids::rendering, thread_ids::rendering);
    owner_context.creation_context = &owner_configuration;
    owner_context.communication = &probe.owner_communication;
    TDeviceWorker owner_worker{ owner_context };
    COwnerPeer& owner = (owner_first || prep_first) ? owner_worker.peer_work() : direct_owner;
    probe.device_owner = &owner;
    const rendering::SWorkerLink owner_link{ { 71u }, { 9u }, { 10u } }, prep_link{ { 71u }, { 10u }, { 9u } };
    if (owner_first || prep_first)
    {
        probe.device_worker = &owner_worker;
        probe.start_worker();
        probe.owner_event(modules::EExecutionEvent::start);
        modules::SExecutionNotification participation;
        participation.correlation = 0;
        participation.connection_status = connections::EStatus::success;
        probe.owner_event(modules::EExecutionEvent::participation, participation);
        probe.owner_event(modules::EExecutionEvent::connection_offered, probe.owner_link());
        probe.owner_event(modules::EExecutionEvent::connection_available, probe.owner_link());
        TEST_EXPECT(test, probe.owner_progress.ready);
    }
    else owner.activate(owner_link);
    TEST_EXPECT(test, (owner.begin(EControl::ensure, 0u, {}) == EOutcome::success));
    SMessage instance;
    bool created{};
    for (unsigned turn = 0u; turn < 40u; ++turn)
    {
        bool continuation{};
        TEST_EXPECT(test, owner.service_local(continuation));
        if (owner.take_result(instance))
        {
            created = true;
            break;
        }
    }
    TEST_EXPECT(test, (created && (instance.outcome == EOutcome::success) && (instance.generation == 1u)));
    SDeviceRequest request;
    request.instance = instance.generation;
    request.purposes = reuse ? k_purpose_graphics : k_purpose_compute;
    TEST_EXPECT(test, (probe.prep.devices().control(EControl::ensure, request) == EDeviceOutcome::success));
    const auto prepare_workers = [&]()
    {
        modules::SExecutionNotification preparation;
        preparation.instance = { 8u };
        preparation.preparation = 88u;
        if (owner_first)
        {
            preparation.first = { 9u };
            probe.owner_event(modules::EExecutionEvent::prepare_shutdown, preparation);
            TEST_EXPECT(test, (probe.owner_progress.disposition == modules::EPreparationDisposition::pending));
            TEST_EXPECT(test, (probe.worker_markers == 0u));
            TEST_EXPECT(test, vulkan_tests::driver().live);
            preparation.first = { 10u };
            probe.worker_event(modules::EExecutionEvent::prepare_shutdown, preparation);
        }
        else
        {
            preparation.first = { 10u };
            probe.worker_event(modules::EExecutionEvent::prepare_shutdown, preparation);
            TEST_EXPECT(test, (probe.worker_progress.disposition == modules::EPreparationDisposition::pending));
            TEST_EXPECT(test, (probe.owner_markers == 0u));
            TEST_EXPECT(test, vulkan_tests::driver().live);
            preparation.first = { 9u };
            probe.owner_event(modules::EExecutionEvent::prepare_shutdown, preparation);
        }
        for (unsigned turn = 0u; turn < 2000u; ++turn)
        {
            probe.turn();
            if ((probe.owner_progress.disposition == modules::EPreparationDisposition::complete) &&
                (probe.worker_progress.disposition == modules::EPreparationDisposition::complete))
            {
                break;
            }
        }
        TEST_EXPECT(test, ((probe.owner_progress.disposition == modules::EPreparationDisposition::complete) &&
            (probe.worker_progress.disposition == modules::EPreparationDisposition::complete)));
        TEST_EXPECT(test, ((probe.owner_markers == 1u) && (probe.worker_markers == 1u) &&
            !owner.pending() && !probe.prep.pending() && !vulkan_tests::driver().live));
        TEST_EXPECT(test, (device_tests::destroyed_devices() == device_tests::created_devices()));
        probe.owner_event(modules::EExecutionEvent::stop);
        probe.worker_event(modules::EExecutionEvent::stop);
        TEST_EXPECT(test, (probe.owner_progress.work_complete && probe.worker_progress.work_complete));
    };
    if (worker_selection)
    {
        for (unsigned turn = 0u; !SDevicePeerTestAccess::discovering(probe.prep.devices()) && (turn < 2000u); ++turn) probe.turn();
        TEST_EXPECT(test, SDevicePeerTestAccess::discovering(probe.prep.devices()));
        prepare_workers();
        return;
    }
    const auto settle_loss = [&]()
    {
        TEST_EXPECT(test, (owner.local_quiescent(owner_link) && probe.prep.local_quiescent(prep_link)));
        TEST_EXPECT(test, !owner.retired({ { 72u }, { 9u }, { 10u } }));
        TEST_EXPECT(test, owner.retired(owner_link));
        TEST_EXPECT(test, probe.prep.retired(prep_link));
        // Host's exact retirement accounts undeliverable FIFO records. The
        // fixture does not deliver their pointer fields after that boundary.
        probe.pods.clear();
        probe.replies.clear();
        for (unsigned turn = 0u; turn < 12u; ++turn)
        {
            bool continuation{};
            TEST_EXPECT(test, owner.service_local(continuation));
            TEST_EXPECT(test, probe.prep.service_local(continuation));
        }
        TEST_EXPECT(test, (!owner.pending() && !probe.prep.pending() && !vulkan_tests::driver().live));
        TEST_EXPECT(test, (device_tests::destroyed_devices() == device_tests::created_devices()));
    };
    if (result_loss || busy_cancel || busy_late_cancel)
    {
        for (unsigned turn = 0u; !SDevicePeerTestAccess::result_exposed(owner) && (turn < 2000u); ++turn) probe.turn();
        TEST_EXPECT(test, SDevicePeerTestAccess::result_exposed(owner));
        const SDeviceResult retained = SDevicePeerTestAccess::result(owner);
        if (busy_cancel || busy_late_cancel)
        {
            SDeviceMessage control;
            control.kind = EDeviceMessage::control;
            control.instance = request.instance;
            SDeviceControl setup;
            setup.request = request;
            control.descriptor = &setup;
            control.descriptor_size = sizeof(setup);
            TEST_EXPECT(test, owner.receive(threading::make_pod_message(100, control), false));
            probe.owner_busy = true;
            TEST_EXPECT(test, owner.service(probe.owner_communication, { 71u }, false, probe.dependency));
            SDeviceMessage cancel;
            cancel.kind = EDeviceMessage::cancel;
            if (busy_cancel)
            {
                TEST_EXPECT(test, owner.receive(threading::make_pod_message(100, cancel), false));
                TEST_EXPECT(test, !owner.receive(threading::make_pod_message(100, cancel), false));
            }
            probe.owner_busy = false;
            TEST_EXPECT(test, owner.service(probe.owner_communication, { 71u }, false, probe.dependency));
            unsigned refusals{};
            for (const threading::CErasedPodMsg& reply : probe.replies)
            {
                if (reply.query_async_slot() != 100)
                {
                    continue;
                }
                SDeviceMessage refused;
                TEST_EXPECT(test, (reply.copy_payload_to(refused) && (refused.kind == EDeviceMessage::result) &&
                    (refused.outcome == static_cast<std::uint32_t>(EDeviceOutcome::busy)) && !refused.descriptor && !refused.descriptor_size));
                ++refusals;
            }
            TEST_EXPECT(test, (refusals == 1u));
            if (busy_late_cancel)
            {
                TEST_EXPECT(test, owner.receive(threading::make_pod_message(100, cancel), false));
                TEST_EXPECT(test, !owner.receive(threading::make_pod_message(100, cancel), false));
            }
            TEST_EXPECT(test, (std::memcmp(&retained, &SDevicePeerTestAccess::result(owner), sizeof(retained)) == 0));
        }
        owner.lost(owner_link);
        probe.prep.lost(prep_link);
        bool continuation{};
        TEST_EXPECT(test, owner.service_local(continuation));
        TEST_EXPECT(test, (std::memcmp(&retained, &SDevicePeerTestAccess::result(owner), sizeof(retained)) == 0));
        TEST_EXPECT(test, (owner.pending() && vulkan_tests::driver().live));
        settle_loss();
        return;
    }
    if (selection_loss)
    {
        for (unsigned turn = 0u; !SDevicePeerTestAccess::selecting(owner) && (turn < 2000u); ++turn) probe.turn();
        TEST_EXPECT(test, SDevicePeerTestAccess::selecting(owner));
        owner.lost(owner_link);
        probe.prep.lost(prep_link);
        TEST_EXPECT(test, (owner.local_quiescent(owner_link) && probe.prep.local_quiescent(prep_link)));
        TEST_EXPECT(test, (!SDevicePeerTestAccess::selecting(owner) && vulkan_tests::driver().live));
        bool continuation{};
        TEST_EXPECT(test, owner.service_local(continuation));
        TEST_EXPECT(test, (!SDevicePeerTestAccess::selecting(owner) && vulkan_tests::driver().live));
        TEST_EXPECT(test, !owner.retired({ { 72u }, { 9u }, { 10u } }));
        TEST_EXPECT(test, probe.prep.retired(prep_link));
        TEST_EXPECT(test, !probe.prep.audit().selection_pinned());
        TEST_EXPECT(test, owner.retired(owner_link));
        for (unsigned turn = 0u; turn < 8u; ++turn)
        {
            TEST_EXPECT(test, owner.service_local(continuation));
            TEST_EXPECT(test, probe.prep.service_local(continuation));
        }
        TEST_EXPECT(test, (!owner.pending() && !probe.prep.pending() && !vulkan_tests::driver().live));
        return;
    }
    SDeviceResult result;
    TEST_EXPECT(test, finish_device(probe, result));
    TEST_EXPECT(test, ((result.failure.outcome == EDeviceOutcome::success) && (result.generation == 1u) && result.cleanup_complete &&
        (result.enabled.purposes == request.purposes) && (device_tests::created_devices() == 1u)));
    TEST_EXPECT(test, (probe.prep.devices().request_access(instance.generation, result.generation) == EDeviceOutcome::success));
    if (reuse)
    {
        for (unsigned turn = 0u; !SDevicePeerTestAccess::grant_exposed(owner) && (turn < 40u); ++turn) probe.turn();
        threading::CErasedPodMsg held;
        SDeviceMessage grant;
        for (std::size_t i = 0u; i < probe.replies.size(); ++i)
        {
            SDeviceMessage message;
            if (probe.replies[i].copy_payload_to(message) && (message.kind == EDeviceMessage::grant))
            {
                held = probe.replies[i];
                grant = message;
                probe.replies.erase(probe.replies.begin() + i);
                break;
            }
        }
        TEST_EXPECT(test, (grant.descriptor && (grant.descriptor_size == sizeof(SDeviceAccess)) && grant.grant));
        SDeviceAccess original;
        if (grant.descriptor) std::memcpy(&original, grant.descriptor, sizeof(original));
        for (const std::uint32_t purpose : { k_purpose_compute, k_purpose_compute | k_purpose_graphics })
        {
            request.device = result.generation;
            request.purposes = purpose;
            TEST_EXPECT(test, (probe.prep.devices().control(EControl::ensure, request) == EDeviceOutcome::success));
            TEST_EXPECT(test, (finish_device(probe, result) && (result.failure.outcome == EDeviceOutcome::success) &&
                (result.generation == original.generation) && !result.old_retired &&
                (result.enabled.purposes == k_purpose_graphics) && (device_tests::created_devices() == 1u) &&
                !device_tests::destroyed_devices() && (SDevicePeerTestAccess::grant(owner) == grant.grant)));
            TEST_EXPECT(test, (grant.descriptor && (std::memcmp(&original, grant.descriptor, sizeof(original)) == 0)));
            if (purpose == k_purpose_compute)
            {
                // The first compatible reuse completed while this exact grant
                // was published but unconsumed; consume it without replacing it.
                TEST_EXPECT(test, probe.prep.receive(held, false));
            }
            SDeviceAccess observed;
            TEST_EXPECT(test, probe.prep.devices().query(&copy_device_access, &observed));
            TEST_EXPECT(test, (std::memcmp(&original, &observed, sizeof(original)) == 0));
            for (unsigned turn = 0u; turn < 4u; ++turn) probe.turn();
        }
        probe.prep.close();
        owner.close();
        for (unsigned turn = 0u; (owner.pending() || probe.prep.pending()) && (turn < 120u); ++turn) probe.turn();
        TEST_EXPECT(test, (!owner.pending() && !probe.prep.pending() && !vulkan_tests::driver().live &&
            (device_tests::destroyed_devices() == 1u)));
        return;
    }
    if (grant_loss || wake_loss)
    {
        probe.owner_wake_failed = probe.expect_owner_failure = wake_loss;
        for (unsigned turn = 0u; !SDevicePeerTestAccess::grant_exposed(owner) && (turn < 40u); ++turn) probe.turn();
        TEST_EXPECT(test, (SDevicePeerTestAccess::grant_exposed(owner) && SDevicePeerTestAccess::live(owner)));
        TEST_EXPECT(test, (probe.owner_failure_observed == wake_loss));
        owner.lost(owner_link);
        probe.prep.lost(prep_link);
        bool continuation{};
        TEST_EXPECT(test, owner.service_local(continuation));
        TEST_EXPECT(test, SDevicePeerTestAccess::live(owner));
        settle_loss();
        return;
    }
    const auto query = [](void*, const SDeviceAccess& access) noexcept
    {
        return access.resolve(access.device, "vkDestroyDevice") != nullptr;
    };
    bool accessed{};
    for (unsigned turn = 0u; !accessed && (turn < 40u); ++turn)
    {
        probe.turn();
        accessed = probe.prep.devices().query(query, nullptr);
    }
    TEST_EXPECT(test, accessed);
    if (owner_first || prep_first)
    {
        TEST_EXPECT(test, SDevicePeerTestAccess::grant_exposed(owner));
        prepare_workers();
        return;
    }
    if (held_loss)
    {
        struct SCall { tests::TTestContext& test; COwnerPeer& owner; CPrepPeer& prep; rendering::SWorkerLink owner_link, prep_link; };
        SCall call{ test, owner, probe.prep, owner_link, prep_link };
        const auto lose = [](void* const value, const SDeviceAccess&) noexcept
        {
            SCall& call = *static_cast<SCall*>(value);
            call.owner.lost(call.owner_link);
            call.prep.lost(call.prep_link);
            TEST_EXPECT(call.test, !call.prep.local_quiescent(call.prep_link));
            TEST_EXPECT(call.test, SDevicePeerTestAccess::live(call.owner));
            return true;
        };
        TEST_EXPECT(test, probe.prep.devices().query(lose, &call));
        TEST_EXPECT(test, SDevicePeerTestAccess::live(owner));
        settle_loss();
        return;
    }
    if (return_busy)
    {
        probe.busy = true;
        probe.prep.devices().return_access();
        for (unsigned turn = 0u; turn < 6u; ++turn) probe.turn();
        TEST_EXPECT(test, (!probe.prep.devices().query(query, nullptr) && SDevicePeerTestAccess::grant_exposed(owner) &&
            SDevicePeerTestAccess::live(owner) && !device_tests::destroyed_devices()));
        probe.busy = false;
    }
    if (pre_cancel || post_cancel || created_cancel || preflight_failure || stale)
    {
        request.device = result.generation;
        if (preflight_failure) request.limits.calls = 1u;
        if (stale)
        {
            request.selection = EDeviceSelection::current;
            request.owner = UINT64_MAX;
            request.capture = request.local = 1u;
        }
        TEST_EXPECT(test, (probe.prep.devices().control(EControl::transition, request) == EDeviceOutcome::success));
        if (pre_cancel) TEST_EXPECT(test, probe.prep.devices().cancel());
        if (post_cancel || created_cancel)
        {
            for (unsigned turn = 0u; turn < 2000u; ++turn)
            {
                probe.turn();
                if (created_cancel ? SDevicePeerTestAccess::candidate_created(owner) : SDevicePeerTestAccess::draining(owner))
                {
                    break;
                }
            }
            TEST_EXPECT(test, created_cancel ? SDevicePeerTestAccess::candidate_created(owner) : SDevicePeerTestAccess::draining(owner));
            TEST_EXPECT(test, probe.prep.devices().cancel());
            if (created_cancel)
            {
                TEST_EXPECT(test, probe.prep.service(probe.communication, { 71u }, false, probe.dependency));
                TEST_EXPECT(test, !probe.pods.empty());
                const threading::CErasedPodMsg cancel = probe.pods.front();
                probe.pods.erase(probe.pods.begin());
                SDeviceMessage message;
                TEST_EXPECT(test, (cancel.copy_payload_to(message) && (message.kind == EDeviceMessage::cancel)));
                TEST_EXPECT(test, owner.receive(cancel, false));
            }
        }
        TEST_EXPECT(test, finish_device(probe, result));
        const EDeviceOutcome expected = stale ? EDeviceOutcome::stale : (preflight_failure ? EDeviceOutcome::limit : EDeviceOutcome::cancelled);
        TEST_EXPECT(test, (result.failure.outcome == expected));
        if (post_cancel || created_cancel)
        {
            TEST_EXPECT(test, (!result.generation && result.old_retired && (result.previous == 1u) &&
                (device_tests::destroyed_devices() == (created_cancel ? 2u : 1u))));
        }
        else TEST_EXPECT(test, ((result.generation == 1u) && !result.old_retired && !device_tests::destroyed_devices()));
        probe.prep.close();
        owner.close();
        for (unsigned turn = 0u; (owner.pending() || probe.prep.pending()) && (turn < 120u); ++turn) probe.turn();
        TEST_EXPECT(test, (!owner.pending() && !probe.prep.pending() && !vulkan_tests::driver().live));
        return;
    }
    if (!failure)
    {
        SDeviceAccess original_access;
        if (!return_busy) TEST_EXPECT(test, probe.prep.devices().query(&copy_device_access, &original_access));
        TEST_EXPECT(test, (probe.prep.devices().control(EControl::ensure, request) == EDeviceOutcome::success));
        TEST_EXPECT(test, (finish_device(probe, result) && (result.failure.outcome == EDeviceOutcome::success) &&
            (result.generation == 1u) && (device_tests::created_devices() == 1u)));
        const std::uint64_t capture = result.selected.capture;
        const std::uint64_t grant = SDevicePeerTestAccess::grant(owner);
        request.selection = EDeviceSelection::uuid;
        std::memcpy(request.uuid, result.selected.uuid, sizeof(request.uuid));
        TEST_EXPECT(test, (probe.prep.devices().control(EControl::ensure, request) == EDeviceOutcome::success));
        TEST_EXPECT(test, (finish_device(probe, result) && (result.failure.outcome == EDeviceOutcome::success) &&
            (result.selected.capture > capture) && (result.generation == 1u) && (device_tests::created_devices() == 1u)));
        request.selection = EDeviceSelection::current;
        request.owner = result.selected.owner;
        request.capture = result.selected.capture;
        request.local = result.selected.local;
        std::memset(request.uuid, 0, sizeof(request.uuid));
        TEST_EXPECT(test, (probe.prep.devices().control(EControl::ensure, request) == EDeviceOutcome::success));
        TEST_EXPECT(test, (finish_device(probe, result) && (result.failure.outcome == EDeviceOutcome::success) &&
            (result.selected.capture == request.capture) && (result.generation == 1u) &&
            (SDevicePeerTestAccess::grant(owner) == grant) && (device_tests::created_devices() == 1u) && !device_tests::destroyed_devices()));
        TEST_EXPECT(test, (probe.prep.devices().query(query, nullptr) == !return_busy));
        request.selection = EDeviceSelection::automatic;
        request.owner = request.capture = request.local = 0u;
        request.purposes |= k_purpose_graphics;
        TEST_EXPECT(test, (probe.prep.devices().control(EControl::ensure, request) == EDeviceOutcome::success));
        TEST_EXPECT(test, (finish_device(probe, result) && (result.failure.outcome == EDeviceOutcome::success) &&
            (result.generation == 1u) && !result.old_retired && (device_tests::destroyed_devices() == 0u)));
        if (!return_busy)
        {
            SDeviceAccess observed;
            TEST_EXPECT(test, probe.prep.devices().query(&copy_device_access, &observed));
            TEST_EXPECT(test, ((std::memcmp(&original_access, &observed, sizeof(observed)) == 0) &&
                (SDevicePeerTestAccess::grant(owner) == grant) && (result.enabled.purposes == k_purpose_compute)));
        }
    }
    request.device = result.generation;
    if (failure) device_tests::fail_creation(true);
    TEST_EXPECT(test, (probe.prep.devices().control(EControl::transition, request) == EDeviceOutcome::success));
    TEST_EXPECT(test, finish_device(probe, result));
    TEST_EXPECT(test, (result.old_retired && (device_tests::created_devices() == 2u) && (device_tests::destroyed_devices() == 1u)));
    TEST_EXPECT(test, !probe.prep.devices().query(query, nullptr));
    if (failure)
    {
        TEST_EXPECT(test, (!result.generation && (result.failure.outcome == EDeviceOutcome::creation_failed) &&
            result.failure.has_native && (result.failure.native == VK_ERROR_OUT_OF_DEVICE_MEMORY) && vulkan_tests::driver().live));
    }
    else TEST_EXPECT(test, ((result.generation == 2u) && (result.failure.outcome == EDeviceOutcome::success)));
    device_tests::fail_creation(false);
    probe.prep.close();
    owner.close();
    for (unsigned turn = 0u; (owner.pending() || probe.prep.pending() || !probe.pods.empty() || !probe.replies.empty()) && (turn < 120u); ++turn)
    {
        probe.turn();
    }
    TEST_EXPECT(test, (!owner.pending() && !probe.prep.pending() && !vulkan_tests::driver().live));
    TEST_EXPECT(test, (device_tests::destroyed_devices() == (failure ? 1u : 2u)));
}

}   //  namespace audit_tests
