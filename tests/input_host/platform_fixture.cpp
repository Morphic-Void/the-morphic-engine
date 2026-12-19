
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    platform_fixture.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    10 Nov 26
//
//  Real Platform acceptance variant: borrowed feeds, synthetic adapters and traces.

#include <cstdlib>
#include <cstring>
#include <algorithm>
#include "tests/host_pump/report_preparation_markers.hpp"
#include "tests/input_host/platform_access.hpp"
#include "platform/runtime/platform_runtime.hpp"
#include "platform/runtime/input_acceptance.hpp"
#include "containers/TInstance.hpp"
#include "debug/macros.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#if MV_PLATFORM_LINUX
#include "tests/support/evdev.hpp"
#endif


namespace platform::acceptance
{
using namespace input_host;
using services::EServiceStatus;
using runtime::SInputAcceptanceAccess;

struct SDevice
{
    SFeed history[k_history_capacity];
    std::uint32_t head{}, count{};
    std::uint64_t instance{}, ordinal{}, last_observation{}, seen_loss{};
    bool lost{};
};

struct SState
{
    explicit SState(const modules::SExecutionContext& source) noexcept : context{ source }, communication{ *source.communication } {}
    const modules::SExecutionContext context;
    const modules::CCommunication communication;
    SShared shared;
    runtime::CPlatformRuntime* runtime{};
    SView view;
    services::SDispatchedCommand acquisition;
    services::SServiceBorrow borrow;
    services::EServiceQuiescence quiescence{ services::EServiceQuiescence::none };
    std::int32_t completion{ -1 }, freeze_completion{ -1 };
    std::int32_t secondary_cleanup_completion{ -1 };
    services::ServiceRequest secondary_cleanup_request;
    bool offered{}, completed{}, retiring{}, freeze_requested{}, native{};
    bool controllers_started{}, report_case{}, report_hold{}, report_departure{}, overlap{};
    std::uint64_t delay_end{};
    std::uint32_t report_ordinal{}, report_steps{};
    std::uint64_t next_device{ 1u }, next_origin{}, pump_start{};
    platform::system::CPerfCountConversion conversion;
    SDevice devices[4];
    float keys[256]{};
#if MV_PLATFORM_LINUX
    tests::TTestContext checks;
    TInstance<tests::SEvdevCalls> evdev;
    std::uint64_t next_report{};
    unsigned remaining_reports{};
#endif
};
static TInstance<SState>& state_owner() noexcept
{
    static TInstance<SState> state;
    return state;
}

static bool option(const char* const name, const char* const expected) noexcept
{
#if MV_PLATFORM_WINDOWS
    char buffer[64]{};
    std::size_t size = 0u;
    return (getenv_s(&size, buffer, sizeof(buffer), name) == 0) && (std::strcmp(buffer, expected) == 0);
#else
    const char* const value = std::getenv(name);
    return value && (std::strcmp(value, expected) == 0);
#endif
}
bool report_withdrawal_case() noexcept { return option("MORPHIC_PUMP_CASE", "report-preparation-cancel"); }
bool report_preparation_case() noexcept { return report_withdrawal_case() || option("MORPHIC_PUMP_CASE", "report-preparation-finish"); }
bool observed_global_closure() noexcept
{
    return !report_preparation_case() || pump_tests::preparation::mark("global-closed");
}
bool hold_admitted_schema() noexcept
{
    platform::threading::CWaitDeadline deadline;
    return (deadline.set_after_milliseconds(8000u).code == platform::threading::EWaitError::none) &&
        pump_tests::preparation::mark("schema-admitted") && pump_tests::preparation::await_marker("resume-report", deadline);
}
bool report_publication_result() noexcept { return pump_tests::preparation::mark("publication-settled"); }
bool withdrawal_issued(const modules::CCommunication& communication) noexcept
{
    platform::threading::CWaitDeadline deadline;
    return (deadline.set_after_milliseconds(8000u).code == platform::threading::EWaitError::none) &&
        pump_tests::preparation::consumed_through(communication, deadline);
}
static native::EReportStep report_step(native::SReportSession& session) noexcept
{
    using namespace platform_report_v1;
    SState& state = *state_owner();
    runtime::SReportCandidate& candidate = session.candidate;
    PlatformReportHeader& header = candidate.header;
    if (state.report_ordinal != header.capture_id)
    {
        state.report_ordinal = static_cast<std::uint32_t>(header.capture_id);
        state.report_steps = 0u;
        state.delay_end = 0u;
    }
    if (state.report_hold) return native::EReportStep::more;
    if (state.report_departure && (state.report_ordinal == 2u))
    {
        std::uint64_t now{};
        if (session.clock.read(now).code != platform::threading::EWaitError::none)
        {
            session.failure = { reports::EStage::capture, reports::EReason::clock_failed };
            return native::EReportStep::failed;
        }
        if (!state.delay_end) state.delay_end = now + UINT64_C(250000000);
        if (now < state.delay_end)
        {
            return native::EReportStep::more;
        }
    }
    if (!state.report_departure && !report_preparation_case() && (state.report_ordinal == 2u))
    {
        session.failure = { reports::EStage::capture, reports::EReason::native_failure, reports::EErrorDomain::win32, 31u };
        return native::EReportStep::failed;
    }
    //  A check-only step lets the Executive exercise overlapping public requests.
    const bool denied = state.report_ordinal == 4u;
    if (++state.report_steps <= (denied ? 1u : 4u)) ++session.native_calls;
    if (state.report_steps < 8u)
    {
        return native::EReportStep::more;
    }
    header.platform = PlatformBackend::windows;
    header.query_profile = PlatformQueryProfile::windows_desktop_discovery_v1;
    header.monitors = { -1, 0, 0u };
    header.discovery = denied ? PlatformDiscovery::unavailable : PlatformDiscovery::captured;
    header.coverage = denied ? PlatformCoverage::limited : PlatformCoverage::complete;
    header.inventory_query_id = 1u;
    header.consistency_query_id = 2u;
    if (state.report_ordinal == 3u) --header.native_limits.query_passes;
    const schema::SSpanReference absent{ -1, 0, 0u };
    if (denied)
    {
        header.adapters = header.sources = header.displays = header.paths = header.mode_catalogues = absent;
    }
    const std::uint32_t count = denied ? 2u : 4u;
    header.queries = { 1, 0, count };
    for (std::uint32_t i = 0u; i < count; ++i)
    {
        PlatformQueryResult row{};
        row.id = i + 1u;
        constexpr PlatformQueryKind kinds[]{ PlatformQueryKind::inventory, PlatformQueryKind::consistency_check,
            PlatformQueryKind::desktop_annotation, PlatformQueryKind::adapter_output_inventory };
        constexpr PlatformQueryApi apis[]{ PlatformQueryApi::windows_ccd, PlatformQueryApi::windows_ccd,
            PlatformQueryApi::windows_gdi_devices, PlatformQueryApi::windows_dxgi };
        row.kind = kinds[i];
        row.api = apis[i];
        row.native_flags = (i < 2u) ? 0x51u : 0u;
        row.subject_kind = PlatformSubjectKind::report;
        row.status = PlatformQueryStatus::success;
        row.call_count = row.attempts = 1u;
        row.diagnostic.string_value_id = -1;
        if (denied && !i)
        {
            row.status = PlatformQueryStatus::unavailable;
            row.reason = PlatformQueryReason::access_denied;
            row.error_domain = PlatformErrorDomain::win32;
            row.native_error = 5u;
        }
        else if (denied)
        {
            row.status = PlatformQueryStatus::blocked;
            row.reason = PlatformQueryReason::dependency_missing;
            row.blocked_by_query_id = 1u;
            row.call_count = row.attempts = 0u;
        }
        if (!candidate.queries.push_back(row))
        {
            session.failure = { reports::EStage::capture, reports::EReason::allocation_failed };
            return native::EReportStep::failed;
        }
    }
    if (session.clock.read(header.capture_end_ns).code != platform::threading::EWaitError::none)
    {
        session.failure = { reports::EStage::capture, reports::EReason::clock_failed };
        return native::EReportStep::failed;
    }
    return native::EReportStep::finished;
}

// Keep the second native capture pending across input and Vulkan recreation.
// Park between steps, leaving Platform free to service its other clients.
static native::EReportStep overlap_step(native::SReportSession& session) noexcept
{
    SState& state = *state_owner();
    if ((session.candidate.header.capture_id == 2u) && (state.report_ordinal != 2u))
    {
        std::uint64_t now{};
        if (session.clock.read(now).code != platform::threading::EWaitError::none)
        {
            session.failure = { reports::EStage::capture, reports::EReason::clock_failed };
            return native::EReportStep::failed;
        }
        if (!state.delay_end)
        {
            const native::EReportStep step = native::report_adapter().step(session);
            if (step != native::EReportStep::more)
            {
                return step;
            }
            state.delay_end = now + UINT64_C(5000000000);
            MV_LOG(info, "Input overlap Platform {} capture 2 parked after native calls {}",
                session.candidate.header.platform_instance, session.native_calls);
            if (!pump_tests::preparation::mark("input-refresh.pending")) state.delay_end = now;
        }
        if (now >= state.delay_end)
        {
            session.failure = { reports::EStage::capture, reports::EReason::native_failure };
            return native::EReportStep::failed;
        }
        if (!pump_tests::preparation::marked("input-refresh.resume"))
        {
            session.reply_check_ns = std::max(session.reply_check_ns, (now + UINT64_C(1000000)));
            return native::EReportStep::more;
        }
        state.report_ordinal = 2u;
        MV_LOG(info, "Input overlap Platform {} capture 2 resumed", session.candidate.header.platform_instance);
    }
    return native::report_adapter().step(session);
}

const native::SReportAdapter& report_adapter() noexcept
{
    static constexpr native::SReportAdapter overlap{ &overlap_step };
    if (state_owner()->overlap) return overlap;
    static constexpr native::SReportAdapter injected{ &report_step };
    return state_owner()->report_case ? injected : native::report_adapter();
}

bool initialise(const modules::SExecutionContext& context) noexcept
{
    if (state_owner() || !state_owner().emplace(context))
    {
        MV_LOG(error, "Input fixture: state allocation failed");
        return false;
    }
    SState& state = *state_owner();
    state.report_hold = option("MORPHIC_PUMP_CASE", "platform-report-cancel") || option("MORPHIC_PUMP_CASE", "platform-report-shutdown");
    state.report_departure = option("MORPHIC_PUMP_CASE", "platform-report-departure");
    state.report_case = report_preparation_case() || state.report_hold || state.report_departure || option("MORPHIC_PUMP_CASE", "platform-report-injected");
    state.overlap = option("MORPHIC_INPUT_CASE", "availability-overlap");
    state.native = state.overlap || option("MORPHIC_INPUT_SOURCE", "native");
#if MV_PLATFORM_LINUX
    const bool denied = option("MORPHIC_INPUT_SOURCE", "evdev-denied");
    const bool delivery = option("MORPHIC_INPUT_SOURCE", "evdev-delivery");
    if (denied || delivery || option("MORPHIC_INPUT_SOURCE", "evdev-empty"))
    {
        if (!state.evdev.emplace(state.checks))
        {
            state_owner().reset();
            return false;
        }
        state.evdev->count = delivery ? 4u : (denied ? 1u : 0u);
        if (delivery)
        {
            state.evdev->native_time = true;
            state.evdev->nodes[3].dualsense();
        }
        if (denied) state.evdev->nodes[0].open_error = EACCES;
    }
#endif
    state.shared.tracing = !option("MORPHIC_INPUT_TRACE", "off");
    if (!state.conversion.init())
    {
        MV_LOG(error, "Input fixture: performance-counter conversion initialisation failed");
        state_owner().reset();
        return false;
    }
    if (!state.shared.feed.initialise(k_feed_capacity) ||
        (state.shared.tracing && (!state.shared.traces.resize(k_trace_capacity) || !state.shared.pumps.resize(k_trace_capacity))))
    {
        MV_LOG(error, "Input fixture: feed/trace allocation failed");
        state_owner().reset();
        return false;
    }
    state.view.provider = context.instance;
    state.view.shared = &state.shared;
    return true;
}
void destroy() noexcept
{
#if MV_PLATFORM_LINUX
    if (state_owner() && state_owner()->evdev)
    {
        SState& state = *state_owner();
        state.evdev.reset();
        if (state.checks.failed) MV_LOG(error, "Input fixture: evdev ownership checks failed {}", state.checks.failed);
        else MV_LOG(info, "Input fixture: evdev calls retired and files closed");
    }
#endif
    state_owner().reset();
}
bool retired() noexcept
{
    if (!state_owner()) return true;
    const SState& state = *state_owner();
    return !state.borrow.value;
}

bool command(runtime::CPlatformRuntime& runtime, const services::SDispatchedCommand& dispatched) noexcept
{
    SState& state = *state_owner();
    const std::int32_t completion = SInputAcceptanceAccess::reserve(runtime, dispatched.command);
    if (completion < 0) return false;
    if ((dispatched.command.opcode == k_secondary_cleanup_barrier) && !dispatched.command.payload_size)
    {
        const bool valid = state.borrow.value && !state.shared.closing.load() &&
            (dispatched.requester.value != state.view.consumer.value) &&
            !SInputAcceptanceAccess::connection(runtime, 1u) &&
            !state.shared.secondary_cleanup_waiting.load() && (state.secondary_cleanup_completion < 0);
        if (!valid)
        {
            SInputAcceptanceAccess::complete(runtime, completion, EServiceStatus::invalid_request);
            return true;
        }
        state.secondary_cleanup_request = dispatched.command;
        state.secondary_cleanup_completion = completion;
        state.shared.secondary_cleanup_waiting.store(true);
        return true;
    }
    if ((dispatched.command.opcode == k_release_secondary_cleanup) && !dispatched.command.payload_size)
    {
        const bool valid = state.borrow.value && !state.shared.closing.load() &&
            (dispatched.requester.value == state.view.consumer.value) && (state.secondary_cleanup_completion >= 0);
        if (valid)
        {
            SInputAcceptanceAccess::complete(runtime, state.secondary_cleanup_completion, EServiceStatus::success);
            state.secondary_cleanup_completion = -1;
            state.shared.secondary_cleanup_waiting.store(false);
        }
        SInputAcceptanceAccess::complete(runtime, completion,
            valid ? EServiceStatus::success : EServiceStatus::invalid_request);
        return true;
    }
    if ((dispatched.command.opcode == k_secondary_cleanup_complete) && !dispatched.command.payload_size)
    {
        const bool valid = state.borrow.value &&
            (dispatched.requester.value != state.view.consumer.value) && !state.shared.connection[1].load();
        if (valid) state.shared.secondary_cleanup_complete.store(true);
        SInputAcceptanceAccess::complete(runtime, completion,
            valid ? EServiceStatus::success : EServiceStatus::invalid_request);
        return true;
    }
    if (state.borrow.value && (dispatched.requester.value == state.view.consumer.value) &&
        (dispatched.command.opcode == 2u) && !dispatched.command.payload_size)
    {
        if (state.shared.frozen.load())
        {
            SInputAcceptanceAccess::complete(runtime, completion, EServiceStatus::success);
            return true;
        }
        if (state.freeze_requested)
        {
            SInputAcceptanceAccess::complete(runtime, completion, EServiceStatus::busy);
            return true;
        }
        state.freeze_requested = true;
        state.freeze_completion = completion;
        state.shared.freeze.requested.store(true, std::memory_order_release);
        return true;
    }
    if (state.offered || (dispatched.command.opcode != 1u) || dispatched.command.payload_size)
    {
        SInputAcceptanceAccess::complete(runtime, completion, EServiceStatus::invalid_request);
        return true;
    }
    state.acquisition = dispatched;
    state.completion = completion;
    state.view.consumer = dispatched.requester;
    state.offered = true;
    return true;
}
void message(const ::threading::CErasedPodMsg& message) noexcept
{
    if (!state_owner()) return;
    SState& state = *state_owner();
    services::ServiceBorrowControl control;
    services::ServiceRequestCancelled cancellation;
    if (message.copy_payload_to(cancellation) && (state.secondary_cleanup_completion >= 0) &&
        (cancellation.route.value == state.secondary_cleanup_request.route.value) &&
        (cancellation.request.value == state.secondary_cleanup_request.request.value))
    {
        SInputAcceptanceAccess::complete(*state.runtime, state.secondary_cleanup_completion, EServiceStatus::cancelled);
        state.secondary_cleanup_completion = -1;
        state.shared.secondary_cleanup_waiting.store(false);
    }
    if (message.copy_payload_to(control) && (control.borrow.value == state.borrow.value) && state.borrow.value &&
        (control.route.value == state.acquisition.command.route.value) && (control.request.value == state.acquisition.command.request.value))
    {
        state.shared.closing.store(true);
        if (control.control == services::EServiceBorrowControl::consumer_quiescent) state.quiescence = control.quiescence;
    }
    else if (message.copy_payload_to(cancellation) && state.offered &&
        (cancellation.route.value == state.acquisition.command.route.value) && (cancellation.request.value == state.acquisition.command.request.value))
    {
        state.shared.closing.store(true);
    }
}
void progress(runtime::CPlatformRuntime& runtime, const bool stopping) noexcept
{
    if (!state_owner()) return;
    SState& state = *state_owner();
    if (stopping) state.shared.closing.store(true);
    if (state.shared.closing.load() && (state.secondary_cleanup_completion >= 0))
    {
        SInputAcceptanceAccess::complete(runtime, state.secondary_cleanup_completion, EServiceStatus::closing);
        state.secondary_cleanup_completion = -1;
        state.shared.secondary_cleanup_waiting.store(false);
    }
    if (state.shared.closing.load() && (state.freeze_completion >= 0))
    {
        SInputAcceptanceAccess::complete(runtime, state.freeze_completion, EServiceStatus::closing);
        state.freeze_completion = -1;
    }
    if (state.offered && !state.completed)
    {
        EServiceStatus status = EServiceStatus::closing;
        const services::SServiceBorrowOffer offer{ state.acquisition.command.route, state.acquisition.command.request,
            { &state.view, sizeof(state.view), 1u } };
        if (!state.shared.closing.load() || SInputAcceptanceAccess::services(runtime).preparing(offer))
        {
            status = SInputAcceptanceAccess::services(runtime).prepare_borrow( &offer, &state.borrow);
        }
        if (status != EServiceStatus::busy)
        {
            SInputAcceptanceAccess::complete(runtime, state.completion, status);
            state.completed = true;
        }
    }
    if (state.shared.closing.load() && state.borrow.value)
    {
        if (!state.retiring)
        {
            const EServiceStatus status = SInputAcceptanceAccess::services(runtime).begin_borrow_retirement( state.borrow);
            if (status == EServiceStatus::success) state.retiring = true;
            else if (status != EServiceStatus::busy) state.shared.failed.store(true);
        }
        const bool safe = (state.quiescence == services::EServiceQuiescence::relinquished) ||
            (state.quiescence == services::EServiceQuiescence::execution_ended) ||
            (state.quiescence == services::EServiceQuiescence::never_published);
        if (state.retiring && safe && (SInputAcceptanceAccess::services(runtime).finish_borrow_retirement( state.borrow) == EServiceStatus::success))
        {
            state.borrow = {};
        }
    }
    if (state.shared.frozen.load()) return;
    bool idle = !state.shared.consumer.readable_count() && SInputAcceptanceAccess::idle(runtime);
    for (const SDevice& device : state.devices) idle = idle && !device.count;
    if (idle) state.shared.drained.store(state.shared.consumed.load(), std::memory_order_release);
    for (std::uint32_t index = 0u; index < k_pipe_count; ++index)
    {
        const runtime::CInputConnection* const connection = SInputAcceptanceAccess::connection(runtime, index);
        state.shared.connection[index].store(connection ? connection->view.connection.value : 0u);
        const bool ready = connection && (connection->snapshot().phase == input::EPhase::active) &&
            !connection->snapshot().pending && !connection->snapshot().ingress_pending && !connection->source_baseline_pending &&
            !connection->source_baseline_inflight && !connection->mapper().pending();
        state.shared.ready_connection[index].store(ready ? connection->view.connection.value : 0u);
        for (std::uint32_t stream = 0u; stream < 2u; ++stream)
        {
            const std::uint32_t count = connection ? SInputAcceptanceAccess::occupancy(*connection, stream ? input::k_text : input::k_actions) : 0u;
            state.shared.occupancy[index][stream].store(count);
            if (count > state.shared.high_water[index][stream].load()) state.shared.high_water[index][stream].store(count);
        }
    }
}
static bool ticks(std::uint64_t& value) noexcept
{
    if (sample(value)) return true;
    state_owner()->shared.clock_errors.fetch_add(1u);
    return false;
}
void pump_begin(runtime::CPlatformRuntime& runtime) noexcept
{
    if (state_owner())
    {
        state_owner()->runtime = &runtime;
        state_owner()->pump_start = 0u;
    }
    if (!state_owner() || state_owner()->shared.frozen.load() || !state_owner()->shared.tracing)
    {
        return;
    }
    (void)ticks(state_owner()->pump_start);
}
void pump_end() noexcept
{
    if (!state_owner() || state_owner()->shared.frozen.load())
    {
        return;
    }
    SState& state = *state_owner();
    if (state.shared.tracing)
    {
        std::uint64_t end = 0u;
        if (ticks(end))
        {
            if (state.shared.pump_count < state.shared.pumps.size())
                state.shared.pumps[state.shared.pump_count++] = { state.pump_start, end };
            else ++state.shared.pump_overflow;
        }
    }
    state.pump_start = 0u;
    if (state.freeze_requested && state.runtime)
    {
        SFreezeProgress& progress = state.shared.freeze;
        progress.pumps.fetch_add(1u, std::memory_order_relaxed);
        const std::uint32_t feed = state.shared.consumer.readable_count();
        progress.feed.store(feed, std::memory_order_relaxed);
        bool history = false;
        for (std::uint32_t index = 0u; index < 4u; ++index)
        {
            progress.history[index].store(state.devices[index].count, std::memory_order_relaxed);
            history = history || (state.devices[index].count != 0u);
        }
        const bool idle = SInputAcceptanceAccess::freeze_idle(*state.runtime, progress, state.native);
        if (feed || history || !idle)
        {
            return;
        }
        state.shared.frozen.store(true, std::memory_order_release);
        if (state.freeze_completion >= 0)
        {
            SInputAcceptanceAccess::complete(*state.runtime, state.freeze_completion, EServiceStatus::success);
            state.freeze_completion = -1;
        }
    }
}
void desktop_ingress(runtime::SDesktopTransaction& transaction) noexcept
{
    if (!state_owner() || state_owner()->shared.frozen.load() || !state_owner()->shared.tracing)
    {
        return;
    }
    if (!transaction.trace.observation) transaction.trace.observation = ++state_owner()->next_origin;
    (void)ticks(transaction.trace.ingress);
}
void controller_ingress(native::SControllerReading& reading) noexcept
{
    if (!state_owner() || state_owner()->shared.frozen.load() || !state_owner()->shared.tracing)
    {
        return;
    }
    if (!reading.trace.observation) reading.trace.observation = ++state_owner()->next_origin;
    (void)ticks(reading.trace.ingress);
}
void publication(const runtime::CInputConnection& connection, const std::uint32_t stream,
    const std::uint64_t generation, const std::uint64_t sequence, const bool boundary) noexcept
{
    if (!state_owner() || state_owner()->shared.frozen.load())
    {
        return;
    }
    SState& state = *state_owner();
    const std::uint32_t occupied = SInputAcceptanceAccess::occupancy(connection, stream);
    const std::uint32_t channel = (stream == input::k_text) ? 1u : 0u;
    for (std::uint32_t index = 0u; index < k_pipe_count; ++index)
    {
        if (state.runtime && (SInputAcceptanceAccess::connection(*state.runtime, index) == &connection))
        {
            state.shared.connection[index].store(connection.view.connection.value);
            state.shared.publications[index][channel].fetch_add(1u);
            if (occupied > state.shared.high_water[index][channel].load()) state.shared.high_water[index][channel].store(occupied);
            break;
        }
    }
    if (!state.shared.tracing) return;
    if (state.shared.trace_count == state.shared.traces.size())
    {
        ++state.shared.trace_overflow;
        return;
    }
    const SObservationTrace origin = boundary ? SObservationTrace{} : SInputAcceptanceAccess::origin(connection);
    STrace& trace = state.shared.traces[state.shared.trace_count++];
    trace = { state.context.instance.value, connection.view.connection.value, generation, sequence,
        origin.observation, origin.offered, origin.ingress, 0u, stream, occupied, boundary ? 1u : 0u, 0u };
    //  Last sample before the caller makes this watermark visible to readers.
    (void)ticks(trace.publication);
}

static void arrival(runtime::CPlatformRuntime& runtime, const std::uint32_t index, const bool connected) noexcept
{
    SState& state = *state_owner();
    SDevice& device = state.devices[index];
    if (device.instance) runtime.controller_departed(device.instance);
    device = {};
    if (connected)
    {
        device.instance = state.next_device++;
        native::SControllerInfo info;
        info.device = device.instance;
        std::memcpy(info.name, "Input acceptance controller", 28u);
        runtime.controller_arrived(info);
    }
    state.shared.device_instance[index].store(device.instance);
}
#if MV_PLATFORM_LINUX
//  Model reports already due at read time. No producer thread or wake
//  for the next report, and no dependency on the reader acknowledging it.
static void evdev_burst(tests::SEvdevNode& node) noexcept
{
    SState& state = *state_owner();
    std::uint64_t now{};
    if (threading::query_awake_nanoseconds(now).code != threading::EWaitError::none)
    {
        state.shared.failed.store(true);
        return;
    }
    if (!state.next_report) state.next_report = now;
    for (unsigned i = 0u; (i < 16u) && state.remaining_reports && (state.next_report <= now); ++i)
    {
        node.event(EV_ABS, ABS_X, ((state.remaining_reports & 1u) ? 128 : 255));
        node.report((state.next_report / 1000000000u), ((state.next_report % 1000000000u) / 1000u));
        --state.remaining_reports;
        state.next_report += 4000000u;
    }
    if (!state.remaining_reports) node.before_read = nullptr;
}
#endif

static void drain(runtime::CPlatformRuntime& runtime, const std::uint64_t budget_ns) noexcept
{
    SState& state = *state_owner();
    if (state.native || state.shared.closing.load() || state.shared.frozen.load())
    {
        return;
    }
    platform::threading::CWaitDeadline budget;
    if (budget.set_after_nanoseconds(budget_ns).code != platform::threading::EWaitError::none)
    {
        state.shared.failed.store(true);
        return;
    }
    for (std::uint32_t work = 0u; work < 64u; ++work)
    {
        std::uint64_t remaining = 0u;
        if ((budget.remaining_nanoseconds(remaining).code != platform::threading::EWaitError::none) || !remaining)
        {
            break;
        }
        SFeed frame;
        if (!state.shared.consumer.read(frame)) break;
        if ((frame.session != state.borrow.value) || !state.borrow.value)
        {
            state.shared.failed.store(true);
            continue;
        }
        switch (frame.kind)
        {
            case EFeed::controller:
            {
                if (frame.device >= 4u)
                {
                    state.shared.failed.store(true);
                    break;
                }
#if MV_PLATFORM_LINUX
                if (state.evdev)
                {
                    tests::SEvdevNode& node = state.evdev->nodes[frame.device];
                    if (frame.repeats > 1u)
                    {
                        state.remaining_reports = frame.repeats;
                        node.before_read = &evdev_burst;
                        break;
                    }
                    if (frame.value <= 1u)
                    {
                        node.event(EV_KEY, BTN_SOUTH, (frame.value ? 1 : 0));
                        const int centre = (frame.device == 3u) ? 128 : 0;
                        node.event(EV_ABS, ABS_X, (frame.value ? node.absolute[ABS_X].maximum : centre));
                    }
                    else
                    {
                        const int sign = (frame.value == 2u) ? -1 : ((frame.value == 3u) ? 1 : 0);
                        for (const unsigned key : { BTN_A, BTN_B, BTN_X, BTN_Y, BTN_TL, BTN_TR,
                            BTN_THUMBL, BTN_THUMBR, BTN_START, BTN_SELECT })
                        {
                            node.event(EV_KEY, key, (sign ? 1 : 0));
                        }
                        node.event(EV_ABS, ABS_HAT0X, sign);
                        node.event(EV_ABS, ABS_HAT0Y, sign);
                        for (const unsigned axis : { ABS_X, ABS_Y, ABS_RX, ABS_RY })
                        {
                            node.event(EV_ABS, axis, ((sign < 0) ? -32768 : (sign * 32767)));
                        }
                        node.event(EV_ABS, ABS_Z, (sign ? 1023 : 0));
                        node.event(EV_ABS, ABS_RZ, (sign ? 1023 : 0));
                    }
                    timespec now{};
                    if (::clock_gettime(CLOCK_MONOTONIC, &now)) state.shared.failed.store(true);
                    node.report(now.tv_sec, (now.tv_nsec / 1000));
                    break;
                }
#endif
                SDevice& device = state.devices[frame.device];
                if (!device.instance || (frame.instance != device.instance))
                {
                    break;
                }
                if (frame.observation <= device.last_observation)
                {
                    break;
                }
                if (device.count == k_history_capacity)
                {
                    device.lost = true;
                    device.head = device.count = 0u;
                    state.shared.history_loss.fetch_add(1u);
                }
                device.history[(device.head + device.count) & k_history_mask] = frame;
                ++device.count;
                break;
            }
            case EFeed::key:
            case EFeed::text:
            {
                runtime::SDesktopTransaction transaction;
                transaction.trace = { frame.observation, frame.offered, 0u };
                transaction.repeats = frame.repeats;
                if (frame.kind == EFeed::text)
                {
                    transaction.text = transaction.utf32 = true;
                    transaction.code_unit = frame.value;
                }
                else if (frame.device < 256u)
                {
                    state.keys[frame.device] = frame.value ? 1.0f : 0.0f;
                    transaction.controls[0] = { frame.device, state.keys[frame.device] };
                    transaction.count = 1u;
                }
                else
                {
                    state.shared.failed.store(true);
                    break;
                }
                runtime.desktop_observation(transaction);
                break;
            }
            case EFeed::focus:
            {
                runtime.input_focus(frame.value != 0u);
                break;
            }
            case EFeed::modal:
            {
                runtime.enter_modal(false);
                runtime.leave_modal(false);
                break;
            }
            case EFeed::arrival:
            {
#if MV_PLATFORM_LINUX
                if (state.evdev && (frame.device < 4u))
                {
                    tests::SEvdevNode& node = state.evdev->nodes[frame.device];
                    node.events = POLLHUP;
                    ++node.incarnation;
                    break;
                }
#endif
                if (frame.device < 4u) arrival(runtime, frame.device, frame.value != 0u);
                else state.shared.failed.store(true);
                break;
            }
            case EFeed::history_loss:
            {
#if MV_PLATFORM_LINUX
                if (state.evdev && (frame.device < 4u))
                {
                    state.evdev->nodes[frame.device].event(EV_SYN, SYN_DROPPED, 0);
                    break;
                }
#endif
                if (frame.device < 4u) state.devices[frame.device].lost = true;
                else state.shared.failed.store(true);
                break;
            }
            case EFeed::freeze:
            {
                state.freeze_requested = true;
                state.shared.freeze.requested.store(true, std::memory_order_release);
                break;
            }
        }
        state.shared.consumed.store(frame.observation, std::memory_order_release);
    }
}
static EServiceStatus create_window(native::SWindow& window) noexcept
{
    window.handle = 1u;
    window.instance = 1u;
    platform::windows::SWindowObservation value;
    value.pixel_width = 800u;
    value.pixel_height = 600u;
    value.extent_valid = 1u;
    value.mode = platform::windows::EWindowMode::windowed;
    value.visibility = platform::windows::EVisibility::shown;
    window.runtime->native_observation(value);
    window.established = true;
    window.runtime->input_focus(true);
    return EServiceStatus::success;
}
static bool dispatch_window(native::SWindow& window, const std::uint64_t budget) noexcept
{
    drain(*window.runtime, budget);
    window.work_pending = !state_owner()->shared.closing.load() && !state_owner()->shared.frozen.load() &&
        (state_owner()->shared.consumer.readable_count() != 0u);
    if (!window.work_pending)
    {
        runtime::SInputObservation baseline;
        for (std::uint32_t key = runtime::input_control::k_first_key; key <= runtime::input_control::k_last_key; ++key)
        {
            baseline.controls[baseline.count++] = { key, state_owner()->keys[key] };
        }
        for (std::uint32_t key = runtime::input_control::k_first_mouse_button; key <= runtime::input_control::k_mouse_wheel; ++key)
        {
            baseline.controls[baseline.count++] = { key, state_owner()->keys[key] };
        }
        window.runtime->desktop_quiet(baseline, window.runtime->desktop_epoch());
    }
    return true;
}
static bool destroy_window(native::SWindow& window) noexcept
{
    window.handle = window.instance = 0u;
    window.work_pending = false;
    return true;
}
static bool capture_window(native::SWindow&, const bool) noexcept { return true; }
const native::SWindowAdapter& window_adapter() noexcept
{
    static const native::SWindowAdapter adapter{ &create_window, &dispatch_window, &destroy_window, &capture_window };
    return state_owner()->native ? native::window_adapter() : adapter;
}
static bool initialise_controllers(native::SControllers& source) noexcept
{
    source.state = &*state_owner();
    source.runtime->controller_backend(input::EControllerBackend::ready);
    state_owner()->controllers_started = true;
    for (std::uint32_t index = 0u; index < 4u; ++index) arrival(*source.runtime, index, true);
    return true;
}
static void log_history_pump_timing(const SState& state, const std::uint64_t offered, const std::uint64_t now) noexcept
{
    if (!state.shared.tracing || state.shared.pump_overflow)
    {
        MV_LOG(info, "Input fixture: expiry pump timing unavailable, tracing {}, overflow {}",
            state.shared.tracing, state.shared.pump_overflow);
        return;
    }
    // Read only on the Platform owner thread. Clip every interval to the expired
    // reading's lifetime, excluding unrelated startup work. Bound this one-off
    // diagnostic scan; partial coverage is reported rather than extrapolated.
    constexpr std::uint32_t k_max_samples = 256u;
    std::uint64_t frontier = now, work = 0u, max_work = 0u, max_outside = 0u;
    std::uint32_t completed = 0u, index = state.shared.pump_count;
    const auto include = [&](const std::uint64_t begin, const std::uint64_t end) noexcept
    {
        if ((begin > end) || (end > frontier))
        {
            return false;
        }
        const std::uint64_t clipped_end = std::max(end, offered);
        const std::uint64_t clipped_begin = std::max(begin, offered);
        max_outside = std::max(max_outside, frontier - clipped_end);
        const std::uint64_t duration = clipped_end - clipped_begin;
        work += duration;
        max_work = std::max(max_work, duration);
        frontier = clipped_begin;
        return true;
    };
    bool valid = offered <= now;
    std::uint64_t current = 0u;
    if (valid && state.pump_start)
    {
        valid = include(state.pump_start, now);
        if (valid) current = now - std::max(state.pump_start, offered);
    }
    while (valid && index && (frontier > offered) && (completed < k_max_samples))
    {
        const SPumpTrace& pump = state.shared.pumps[--index];
        valid = include(pump.begin, pump.end);
        if (pump.end > offered) ++completed;
    }
    const bool complete = valid && (!index || (frontier == offered));
    if (complete)
    {
        max_outside = std::max(max_outside, frontier - offered);
        frontier = offered;
    }
    std::uint64_t span_ns{}, work_ns{}, max_work_ns{}, max_outside_ns{}, current_ns{};
    if (!valid || !state.conversion.to_nanoseconds_u64((now - frontier), span_ns) ||
        !state.conversion.to_nanoseconds_u64(work, work_ns) ||
        !state.conversion.to_nanoseconds_u64(max_work, max_work_ns) ||
        !state.conversion.to_nanoseconds_u64(max_outside, max_outside_ns) ||
        !state.conversion.to_nanoseconds_u64(current, current_ns))
    {
        MV_LOG(info, "Input fixture: expiry pump timing unavailable, invalid interval or conversion");
        return;
    }
    MV_LOG(info, "Input fixture: expiry pump completed {}, complete window {}, covered ns {}",
        completed, complete, span_ns);
    MV_LOG(info, "Input fixture: expiry pump ns work {}, max work {}, max outside {}, current elapsed {}",
        work_ns, max_work_ns, max_outside_ns, current_ns);
}
// Snapshot only after the first load expiry, on the Platform owner before discarding history.
static void log_load_expiry(const SState& state, const std::uint64_t now) noexcept
{
    if (!state.runtime || (!option("MORPHIC_INPUT_CASE", "load-smoke") && !option("MORPHIC_INPUT_CASE", "load")))
    {
        return;
    }
    MV_LOG(info, "Input fixture: expiry feed queued {}, consumed observation {}, drained observation {}",
        state.shared.consumer.readable_count(), state.shared.consumed.load(), state.shared.drained.load());
    for (const SDevice& device : state.devices)
    {
        const SFeed& oldest = device.history[device.head];
        std::uint64_t age{};
        const bool timed = device.count && (now >= oldest.offered) &&
            state.conversion.to_nanoseconds_u64((now - oldest.offered), age);
        MV_LOG(info, "Input fixture: expiry controller {} queued {}, oldest observation {}, age ns {}, timed {}, last read {}, runnable {}",
            device.instance, device.count, (device.count ? oldest.observation : 0u), age, timed,
            device.last_observation, SInputAcceptanceAccess::history_runnable(*state.runtime, device.instance));
    }
    for (std::uint32_t index = 1u; index < k_pipe_count; ++index)
    {
        const runtime::CInputConnection* const pipe = SInputAcceptanceAccess::connection(*state.runtime, index);
        if (!pipe) continue;
        MV_LOG(info, "Input fixture: expiry pipe {} mapper pending {}, baseline pending {}, inflight {}, actions occupied {}",
            index, pipe->mapper().pending(), pipe->source_baseline_pending, pipe->source_baseline_inflight,
            SInputAcceptanceAccess::occupancy(*pipe, input::k_actions));
    }
}

static bool expire_history(SDevice& device) noexcept
{
    if (!device.count) return true;
    std::uint64_t now = 0u, age = 0u;
    const std::uint64_t offered = device.history[device.head].offered;
    if (!sample(now) || (now < offered) || !state_owner()->conversion.to_nanoseconds_u64((now - offered), age))
    {
        state_owner()->shared.clock_errors.fetch_add(1u);
        return false;
    }
    if (age > native::k_controller_history_age_ns)
    {
        const std::uint32_t queued = device.count;
        if (!state_owner()->shared.history_loss.load())
        {
            log_load_expiry(*state_owner(), now);
        }
        device.head = device.count = 0u;
        device.lost = true;
        if (state_owner()->shared.history_loss.fetch_add(1u) == 0u)
        {
            MV_LOG(info, "Input fixture: controller history expired at age {} ns, limit {} ns, queued {}",
                age, native::k_controller_history_age_ns, queued);
            log_history_pump_timing(*state_owner(), offered, now);
        }
    }
    return true;
}
static void dispatch_controllers(native::SControllers& source, const std::uint64_t budget) noexcept
{
    drain(*source.runtime, budget);
    SState& state = *state_owner();
    source.work_pending = false;
    if (state.shared.closing.load() || state.shared.frozen.load())
    {
        return;
    }
    source.work_pending = state.shared.consumer.readable_count() != 0u;
    for (SDevice& device : state.devices)
    {
        if (!expire_history(device))
        {
            source.runtime->controller_backend(input::EControllerBackend::failed, UINT32_MAX);
            source.work_pending = false;
            return;
        }
        source.work_pending = source.work_pending || (device.count &&
            SInputAcceptanceAccess::history_runnable(*source.runtime, device.instance));
    }
}
static native::EControllerRead read_controller(native::SControllers&, const std::uint64_t instance,
    const bool baseline, native::SControllerReading& reading) noexcept
{
    for (std::uint32_t index = 0u; index < 4u; ++index)
    {
        SDevice& device = state_owner()->devices[index];
        if (!instance || (device.instance != instance))
        {
            continue;
        }
        const std::uint64_t lost = state_owner()->shared.latest[index].loss.load();
        if (!baseline && !device.lost && device.count)
        {
            if (!expire_history(device))
            {
                return native::EControllerRead::failed;
            }
        }
        if (!baseline && (device.lost || (lost != device.seen_loss)))
        {
            device.lost = false;
            device.seen_loss = lost;
            return native::EControllerRead::history_lost;
        }
        SFeed frame;
        if (baseline)
        {
            if (!state_owner()->shared.latest[index].read(frame))
            {
                return native::EControllerRead::empty;
            }
            if (frame.instance != instance)
            {
                return native::EControllerRead::empty;
            }
            device.head = device.count = 0u;
            device.lost = false;
            device.seen_loss = lost;
        }
        else
        {
            if (!device.count)
            {
                return native::EControllerRead::empty;
            }
            frame = device.history[device.head];
            device.head = (device.head + 1u) & k_history_mask;
            --device.count;
        }
        device.last_observation = frame.observation;
        reading.ordinal = ++device.ordinal;
        reading.time_ns = frame.observation;
        reading.trace = { frame.observation, frame.offered, 0u };
        reading.buttons = frame.value;
        reading.left_x = frame.left_x;
        reading.left_y = frame.left_y;
        reading.right_x = frame.right_x;
        reading.right_y = frame.right_y;
        reading.left_trigger = frame.left_trigger;
        reading.right_trigger = frame.right_trigger;
        return native::EControllerRead::reading;
    }
    return native::EControllerRead::disconnected;
}
static bool destroy_controllers(native::SControllers& source) noexcept
{
    source.state = nullptr;
    source.work_pending = false;
    return true;
}
const native::SControllerAdapter& controller_adapter() noexcept
{
#if MV_PLATFORM_LINUX
    if (state_owner()->evdev)
    {
        return state_owner()->evdev->adapter;
    }
#endif
    static const native::SControllerAdapter adapter{ &initialise_controllers, &dispatch_controllers, &read_controller, &destroy_controllers };
    return state_owner()->native ? native::controller_adapter() : adapter;
}
}
