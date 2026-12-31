
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    ModulePreamble_test_cases.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    22 Nov 26
//
//  Execution boundary, bounded pipe storage and persistent input fairness.

#include "host/runtime/execution/module_lifecycle.hpp"
#include "host/runtime/execution/module_preamble.hpp"
#include "host/runtime/execution/pressure_selection.hpp"
#include "host/runtime/execution/retained_replies.hpp"
#include "host/runtime/execution/output_retry_turn.hpp"
#include "host/threading/CThreadPackage.hpp"
#include "host/runtime/host.hpp"
#include "tests/support/test_context.hpp"
#include "tests/support/test_allocator.hpp"
#include "tests/support/test_scopes.hpp"
#include "tests/support/endpoint_fixture.hpp"
#include "tests/support/thread_helpers.hpp"
#include "tests/environment/test_environment.hpp"
#include "tests/environment/test_paths.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include "framework/services/service_protocol.hpp"
#include "framework/services/provider_client.hpp"
#include "framework/communications/module_tests.hpp"
#include "framework/communications/audio_generator.hpp"
#include "tests/test_suites/Audio_test_suite.hpp"
#include "foundation/platform/threading/thread_lifetime.hpp"
#include "foundation/debug/service.hpp"
#include "executive/runtime/execution_timing.hpp"
#include "tests/support/module_preamble_fixture.hpp"
#include "tests/test_suites/ExecutionFixture_test_cases.hpp"

#if MV_PLATFORM_WINDOWS
#include "platform/windows_include.hpp"
#elif MV_PLATFORM_LINUX
#include "tests/test_suites/HostWait_test_cases.hpp"
#endif

using tests::SDllAllocation;

static_assert(sizeof(modules::SExecutionV1) == ((sizeof(void*) == 8u) ? 80u : 56u));
static_assert(sizeof(modules::SInvocation) == 232u);
static_assert(sizeof(modules::SExecutionNotification) == 152u);
static_assert(offsetof(modules::SExecutionNotification, pod_admission) == 144u);
static_assert(offsetof(modules::SExecutionNotification, preparation) == 104u);
static_assert(sizeof(modules::SExecutionProgress) == 80u);
static_assert(sizeof(modules::SExecutionIntent) == ((sizeof(void*) == 8u) ? 120u : 112u));
static_assert(offsetof(modules::SExecutionIntent, pod_admission) == ((sizeof(void*) == 8u) ? 112u : 104u));
static_assert(offsetof(modules::SExecutionIntent, aggregate) == ((sizeof(void*) == 8u) ? 104u : 96u));

namespace preamble_test_types
{
struct SLocalPod { std::uint32_t value; };
}

MV_REGISTER_LOCAL_TYPE(preamble_test_types::SLocalPod,
    local_type_ids::ops::encode_id(local_type_ids::ops::encode_index(1235u)));

namespace
{
struct SProviderFacade
{
    modules::ESubmission result{ modules::ESubmission::busy };
    threading::CErasedPodMsg published;
    unsigned submissions{ 0u }, publications{ 0u }, failures{ 0u };
    static modules::ESubmission MV_STD_ABI_CALL pod(void* const cookie, const modules::SDestination& destination,
        const threading::CErasedPodMsg& message) noexcept
    {
        SProviderFacade& self = *static_cast<SProviderFacade*>(cookie);
        if (destination.kind != modules::SDestination::EKind::host)
        {
            return modules::ESubmission::invalid;
        }
        ++self.submissions;
        if (modules::accepted(self.result))
        {
            self.published = message;
            ++self.publications;
        }
        return self.result;
    }
    static modules::ESubmission MV_STD_ABI_CALL intent(void* const cookie, const modules::SExecutionIntent& request) noexcept
    {
        SProviderFacade& self = *static_cast<SProviderFacade*>(cookie);
        if (request.kind == modules::SExecutionIntent::EKind::fail)
        {
            ++self.failures;
            return modules::ESubmission::accepted;
        }
        return modules::ESubmission::invalid;
    }
};

void provider_facade_requests(tests::TTestContext& ctx)
{
    static const modules::SCommunicationV1 functions{ &SProviderFacade::pod, nullptr, &SProviderFacade::intent };
    for (const modules::ESubmission result : { modules::ESubmission::accepted, modules::ESubmission::published_wake_failed })
    {
        SProviderFacade state;
        modules::CCommunication communication{ functions, &state };
        services::CProviderClient provider{ communication };
        services::SServiceBorrowOffer offer;
        offer.route = { 1u };
        offer.request = { 2u };
        services::SServiceBorrow borrow;
        for (unsigned attempt = 0u; attempt < 3u; ++attempt)
        {
            TEST_EXPECT(ctx, (provider.prepare_borrow(&offer, &borrow) == services::EServiceStatus::busy));
            TEST_EXPECT(ctx, (provider.idle() && !provider.preparing(offer) && (state.publications == 0u)));
        }
        state.result = result;
        TEST_EXPECT(ctx, (provider.prepare_borrow(&offer, &borrow) == services::EServiceStatus::busy));
        TEST_EXPECT(ctx, (!provider.idle() && provider.preparing(offer) && (state.publications == 1u)));
        const unsigned submissions = state.submissions;
        TEST_EXPECT(ctx, (provider.prepare_borrow(&offer, &borrow) == services::EServiceStatus::busy));
        TEST_EXPECT(ctx, (state.submissions == submissions));
        services::ProviderOperationResult completed;
        completed.status = services::EServiceStatus::success;
        completed.borrow = { 3u };
        TEST_EXPECT(ctx, provider.receive(threading::make_pod_message(state.published.query_async_slot(), completed)));
        TEST_EXPECT(ctx, ((provider.prepare_borrow(&offer, &borrow) == services::EServiceStatus::success) &&
            (borrow.value == 3u) && provider.idle() && (state.publications == 1u)));
        state.result = modules::ESubmission::closed;
        TEST_EXPECT(ctx, ((provider.prepare_borrow(&offer, &borrow) == services::EServiceStatus::closing) && provider.idle()));
        state.result = modules::ESubmission::invalid;
        TEST_EXPECT(ctx, ((provider.prepare_borrow(&offer, &borrow) == services::EServiceStatus::delivery_failed) && provider.idle()));
        TEST_EXPECT(ctx, provider.receive(threading::make_pod_message(-1, completed)));
        TEST_EXPECT(ctx, (state.failures == 1u));
    }
}

void provider_pending_lifetimes(tests::TTestContext& ctx)
{
    static const modules::SCommunicationV1 functions{ &SProviderFacade::pod, nullptr, &SProviderFacade::intent };
    SProviderFacade state;
    state.result = modules::ESubmission::accepted;
    const modules::CCommunication communication{ functions, &state };
    services::CProviderClient provider{ communication };
    threading::CErasedPodMsg published[256];
    services::ServiceReply completion;
    completion.route = { 1u };
    completion.status = services::EServiceStatus::success;
    for (std::uint64_t request = 1u; request <= 257u; ++request)
    {
        completion.request = { request };
        TEST_EXPECT(ctx, (provider.complete(&completion) == services::EServiceStatus::busy));
        if (request <= 256u) published[request - 1u] = state.published;
    }
    TEST_EXPECT(ctx, ((state.submissions == 256u) && (state.publications == 256u)));
    services::ProviderOperationResult result;
    result.status = services::EServiceStatus::success;
    for (std::uint64_t request = 1u; request <= 256u; ++request)
    {
        TEST_EXPECT(ctx, provider.receive(threading::make_pod_message(published[request - 1u].query_async_slot(), result)));
        TEST_EXPECT(ctx, !provider.idle());
        completion.request = { request };
        TEST_EXPECT(ctx, (provider.complete(&completion) == services::EServiceStatus::success));
        TEST_EXPECT(ctx, (provider.idle() == (request == 256u)));
    }
    TEST_EXPECT(ctx, (state.submissions == 256u));
    threading::SNotificationEndpoint notification;
    TEST_EXPECT(ctx, (provider.bind_borrow_notification({ 3u }, { 4u }, &notification) == services::EServiceStatus::busy));
    TEST_EXPECT(ctx, (!provider.retire_bindings({ 3u }) && !provider.idle()));
    TEST_EXPECT(ctx, provider.receive(threading::make_pod_message(state.published.query_async_slot(), result)));
    TEST_EXPECT(ctx, !provider.idle());
    TEST_EXPECT(ctx, (provider.retire_bindings({ 3u }) && provider.idle() && (state.submissions == 257u)));
}

void pressure_diagnostics(tests::TTestContext& ctx)
{
    using Diagnostic = host::CPressureDiagnostic;
    using Report = Diagnostic::EReport;
    Diagnostic pressure;
    constexpr std::uint64_t second = 1000000000u;
    TEST_EXPECT(ctx, (pressure.observe(0u, true, 0u).kind == Report::none));
    TEST_EXPECT(ctx, (pressure.observe((second - 1u), false, 1u).kind == Report::none));
    TEST_EXPECT(ctx, (pressure.observe(second, true, 1u).kind == Report::none));
    std::uint64_t wait = UINT64_MAX;
    pressure.limit_wait(second, wait);
    TEST_EXPECT(ctx, (wait == second));
    const Diagnostic::SReport first = pressure.observe((second + second), true, 2u);
    TEST_EXPECT(ctx, ((first.kind == Report::warning) && (first.duration_ns == second) && (first.progress == 1u)));
    for (std::uint64_t tick = 1u; tick < 5000u; ++tick)
    {
        TEST_EXPECT(ctx, (pressure.observe(((second + second) + (tick * 1000000u)), true, 2u).kind == Report::none));
    }
    TEST_EXPECT(ctx, (pressure.observe((7u * second), true, 3u).kind == Report::warning));
    const Diagnostic::SReport recovery = pressure.observe((8u * second), false, 4u);
    TEST_EXPECT(ctx, ((recovery.kind == Report::recovery) && (recovery.progress == 3u)));
    TEST_EXPECT(ctx, (pressure.observe((8u * second), true, 4u).kind == Report::none));
    TEST_EXPECT(ctx, (pressure.observe((10u * second), true, 4u).kind == Report::none));
    TEST_EXPECT(ctx, (pressure.observe((12u * second), true, 4u).kind == Report::warning));
    TEST_EXPECT(ctx, (pressure.observe((12u * second), false, 4u).kind == Report::recovery));
    wait = UINT64_MAX;
    pressure.limit_wait((12u * second), wait);
    TEST_EXPECT(ctx, (wait == UINT64_MAX));

    Diagnostic starvation;
    TEST_EXPECT(ctx, (starvation.observe(0u, true, 0u, true).kind == Report::none));
    TEST_EXPECT(ctx, (starvation.observe(second, true, 1u, true).kind == Report::none));
    TEST_EXPECT(ctx, (starvation.observe((second + second), true, 1u, true).kind == Report::warning));
    TEST_EXPECT(ctx, (starvation.observe((3u * second), true, 2u, true).kind == Report::recovery));
    TEST_EXPECT(ctx, (starvation.observe((4u * second), false, 2u, true).kind == Report::none));
    //  Blocked/paused sources are not eligible-source starvation, and a retired
    //  identity does not transfer its wait age into the replacement's record.
    starvation = {};
    TEST_EXPECT(ctx, (starvation.observe((20u * second), false, 0u, true).kind == Report::none));
    TEST_EXPECT(ctx, (starvation.observe((21u * second), true, 0u, true).kind == Report::none));
}

void executive_timing_policy(tests::TTestContext& ctx)
{
    struct SClock
    {
        std::uint64_t now{ 100u };
        bool failed{ false };
        static platform::threading::WaitError read(void* const cookie, std::uint64_t& time) noexcept
        {
            SClock& clock = *static_cast<SClock*>(cookie);
            time = clock.now;
            return clock.failed ? platform::threading::WaitError{ platform::threading::EWaitError::invalid_argument, 0u } :
                platform::threading::WaitError{};
        }
    } clock;
    using Status = modules::EBudgetStatus;
    using Event = executive::CTimingAvailability::EEvent;
    const platform::threading::SAwakeClock awake{ &clock, &SClock::read };
    modules::CHostRestrictionPublication publication;
    modules::SHostRestrictionSnapshot snapshot;
    snapshot.generation = 1u;
    TEST_EXPECT(ctx, publication.publish(snapshot));
    executive::TExecutionBudget<> budget{ awake };
    executive::CTimingAvailability availability{ awake };
    TEST_EXPECT(ctx, (budget.start(publication.reader()) == Status::running));
    const modules::SEligibleBudgetAnchor original = budget.anchor();
    TEST_EXPECT(ctx, (budget.publishable() && (original.awake_start_ns == clock.now)));
    snapshot.sampling = 1u;
    TEST_EXPECT(ctx, publication.publish(snapshot));
    TEST_EXPECT(ctx, (budget.observe().status == Status::retry));
    TEST_EXPECT(ctx, (availability.observe(Status::retry).event == Event::none));
    clock.now += UINT64_C(1000000000);
    TEST_EXPECT(ctx, (availability.observe(Status::retry).event == Event::warning));
    //  A domain completion and next-phase start are allowed during retry. The
    //  new publication is held, and neither transition erases the old anchor.
    TEST_EXPECT(ctx, (budget.start(publication.reader()) == Status::retry));
    TEST_EXPECT(ctx, (!budget.publishable() && budget.starting() && (budget.anchor().awake_start_ns == original.awake_start_ns)));
    TEST_EXPECT(ctx, (availability.observe(Status::retry).event == Event::none));
    for (unsigned phase = 0u; phase < 29u; ++phase)
    {
        clock.now += UINT64_C(1000000000);
        TEST_EXPECT(ctx, (budget.start(publication.reader()) == Status::retry));
        TEST_EXPECT(ctx, (budget.anchor().awake_start_ns == original.awake_start_ns));
        const executive::CTimingAvailability::SObservation observed = availability.observe(Status::retry);
        TEST_EXPECT(ctx, (observed.event == ((phase == 28u) ? Event::failure :
            ((((phase + 2u) % 5u) == 1u) ? Event::warning : Event::none))));
    }
    snapshot.sampling = 0u;
    TEST_EXPECT(ctx, publication.publish(snapshot));
    TEST_EXPECT(ctx, (budget.observe().status == Status::running));
    TEST_EXPECT(ctx, (budget.publishable() && !budget.starting() && (budget.anchor().awake_start_ns == clock.now)));
    const executive::CTimingAvailability::SObservation recovery = availability.observe(Status::running);
    TEST_EXPECT(ctx, ((recovery.event == Event::recovery) && (recovery.duration_ns == executive::k_operation_stall_ns) &&
        !availability.retrying()));
    clock.now += 1u;
    TEST_EXPECT(ctx, (availability.observe(Status::retry).event == Event::none));
    clock.now += 1u;
    TEST_EXPECT(ctx, ((availability.observe(Status::restricted).event == Event::none) && !availability.retrying()));
    TEST_EXPECT(ctx, (availability.observe(Status::retry).event == Event::none));
    clock.failed = true;
    TEST_EXPECT(ctx, (availability.observe(Status::retry).event == Event::failure));
    TEST_EXPECT(ctx, (availability.observe(Status::failed).event == Event::failure));
}

void pressure_and_fairness(tests::TTestContext& ctx)
{
    host::SPressureLane lanes[4];
    host::CPressureSelection selector{ lanes, 4u };
    lanes[0] = { 32u, 32u, 0u, 0u, true, false };
    lanes[1] = { 63u, 64u, 0u, 1u, true, false };
    lanes[2] = { 1u, 1024u, 0u, 0u, true, true };
    lanes[3] = { 0u, 32u, 0u, 1u, true, false }; //  Runnable retained head; its ring is empty.
    std::uint32_t last[4]{};
    std::uint32_t visits[4]{};
    for (std::uint32_t turn = 1u; turn <= 160u; ++turn)
    {
        const host::SPressureSelection selected = selector.select();
        TEST_EXPECT(ctx, (selected.lane < 4u));
        if (selected.lane >= 4u) return;
        if (turn == 1u) TEST_EXPECT(ctx, (selected.lane == 0u));
        ++visits[selected.lane];
        last[selected.lane] = turn;
        selector.served(selected.lane);
        //  Model an outer budget that permits only one message on every pump.
        selector.finish(selected, true);
        for (std::uint32_t lane = 0u; lane < 4u; ++lane)
        {
            TEST_EXPECT(ctx, ((turn - last[lane]) <= 36u));
        }
        if (turn == 80u)
        {
            lanes[0].occupied = 1u;
            lanes[1].occupied = 64u; //  Host pressure now leads.
        }
    }
    for (const std::uint32_t count : visits) TEST_EXPECT(ctx, (count != 0u));

    lanes[0].runnable = lanes[1].runnable = lanes[2].runnable = false;
    lanes[0].occupied = 32u; //  A full ring behind a blocked head is not work.
    const host::SPressureSelection retained = selector.select();
    TEST_EXPECT(ctx, (retained.lane == 3u));
    lanes[3].runnable = false;
    TEST_EXPECT(ctx, (selector.select().lane == UINT32_MAX));
    lanes[0].runnable = true; //  Storage/admission change restores eligibility.
    TEST_EXPECT(ctx, (selector.select().lane == 0u));

    host::SPressureLane equal[3];
    host::CPressureSelection rotating{ equal, 3u };
    equal[0] = equal[1] = equal[2] = { 32u, 32u, 0u, 0u, true, false };
    for (std::uint32_t turn = 0u; turn < 3u; ++turn)
    {
        const host::SPressureSelection selected = rotating.select();
        TEST_EXPECT(ctx, (selected.lane == turn));
        rotating.served(selected.lane);
        rotating.finish(selected, true);
    }

    //  Endpoint populations change inside a fixed address table. Remove a
    //  ranked slot before reuse; surviving identities keep their relative order.
    const std::uint32_t first_order = equal[0].order;
    const std::uint32_t last_order = equal[2].order;
    rotating.withdraw(1u);
    equal[1] = {};
    TEST_EXPECT(ctx, (equal[0].order < equal[2].order));
    TEST_EXPECT(ctx, (first_order < last_order));
    equal[1] = { 32u, 32u, 0u, 0u, true, false };
    (void)rotating.select();
    TEST_EXPECT(ctx, ((equal[1].order > equal[0].order) && (equal[1].order > equal[2].order)));
    rotating.withdraw(2u);
    rotating.withdraw(1u);
    TEST_EXPECT(ctx, (rotating.select().lane == 0u));
    rotating.withdraw(0u);
    TEST_EXPECT(ctx, (rotating.select().lane == UINT32_MAX));
    equal[2] = { 1u, 32u, 0u, 0u, true, false };
    TEST_EXPECT(ctx, (rotating.select().lane == 2u));
    TEST_EXPECT(ctx, (equal[2].order == 1u));
}

void bounded_storage(tests::TTestContext& ctx)
{
    modules::SExecutionV1 layout;
    TEST_EXPECT(ctx, layout.is_valid());
    layout.invocation_size = 216u;
    TEST_EXPECT(ctx, !layout.is_valid());
    layout = {};
    layout.progress_size = 56u;
    TEST_EXPECT(ctx, !layout.is_valid());
    layout = {};
    layout.intent_size = (sizeof(void*) == 8u) ? 112u : 104u;
    TEST_EXPECT(ctx, !layout.is_valid());

    tests::TAllocationFailureFixture allocation;
    memory::CMemoryAllocator allocator{ &allocation, &tests::allocate_with_failure, &tests::deallocate_test_memory };
    memory::CMemoryContext context{ allocator, system_ids::host };
    for (const std::uint32_t limit : { 3u, 16u, 17u, 24u, 25u, 32u, 1024u })
    {
        host::TModuleFifo<std::uint32_t> fifo{ context, limit };
        for (std::uint32_t index = 0u; index < limit; ++index)
        {
            TEST_EXPECT(ctx, fifo.ensure_free(1u));
            TEST_EXPECT(ctx, fifo.push(index));
            TEST_EXPECT(ctx, (fifo.capacity() <= limit));
        }
        TEST_EXPECT(ctx, !fifo.ensure_free(1u));
        TEST_EXPECT(ctx, !fifo.push(9999u));
        for (std::uint32_t index = 0u; index < limit; ++index)
        {
            std::uint32_t value = UINT32_MAX;
            TEST_EXPECT(ctx, (fifo.pop(value) && (value == index)));
        }
        TEST_EXPECT(ctx, fifo.ensure_free(limit));
    }
    //  Earlier backing replacements must preserve the backlog and admission limit.
    for (const std::uint32_t full : { 16u, 24u })
    {
        host::TModuleFifo<std::uint32_t> fifo{ context, 25u };
        for (std::uint32_t index = 0u; index < full; ++index)
        {
            TEST_EXPECT(ctx, (fifo.ensure_free(1u) && fifo.push(index)));
        }
        TEST_EXPECT(ctx, (fifo.capacity() == full));
        const std::uint64_t bytes = context.get_live_allocated_bytes();
        allocation.reject_all = true;
        TEST_EXPECT(ctx, !fifo.ensure_free(1u));
        TEST_EXPECT(ctx, !fifo.push(full));
        TEST_EXPECT(ctx, ((fifo.size() == full) && (fifo.capacity() == full)));
        TEST_EXPECT(ctx, (context.get_live_allocated_bytes() == bytes));
        allocation.reject_all = false;
        TEST_EXPECT(ctx, (fifo.ensure_free(1u) && fifo.push(full)));
        TEST_EXPECT(ctx, (fifo.capacity() <= fifo.limit()));
        for (std::uint32_t index = 0u; index <= full; ++index)
        {
            std::uint32_t value = UINT32_MAX;
            TEST_EXPECT(ctx, (fifo.pop(value) && (value == index)));
        }
    }
    TEST_EXPECT(ctx, context.is_attribution_empty());
    host::TModuleFifo<std::uint32_t> refused{ context };
    allocation.reject_all = true;
    TEST_EXPECT(ctx, !refused.ensure_free(1u));
    TEST_EXPECT(ctx, ((refused.size() == 0u) && (refused.capacity() == 0u)));
    allocation.reject_all = false;

    host::CModulePodPipe pipe{ module_ids::executive };
    TEST_EXPECT(ctx, (pipe.post({}) == host::EModulePipePost::invalid));
    TEST_EXPECT(ctx, (pipe.post(threading::make_pod_message(0, services::OpenServiceResult{})) == host::EModulePipePost::not_ready));
    TEST_EXPECT(ctx, !pipe.initialise(context, 33u));
    TEST_EXPECT(ctx, pipe.initialise(context, 32u));
    TEST_EXPECT(ctx, (pipe.post(threading::make_pod_message(0, preamble_test_types::SLocalPod{})) == host::EModulePipePost::invalid));
    TEST_EXPECT(ctx, (pipe.writable_count() == 32u));
    for (std::int32_t index = 0; index < 32; ++index)
    {
        TEST_EXPECT(ctx, (pipe.post(threading::make_pod_message(index, services::OpenServiceResult{})) == host::EModulePipePost::published));
    }
    TEST_EXPECT(ctx, ((pipe.readable_count() == 32u) && (pipe.writable_count() == 0u)));
    TEST_EXPECT(ctx, (pipe.post(threading::make_pod_message(32, services::OpenServiceResult{})) == host::EModulePipePost::full));
    TEST_EXPECT(ctx, (pipe.post({}) == host::EModulePipePost::invalid));
    for (std::int32_t index = 0; index < 32; ++index)
    {
        threading::CErasedPodMsg message;
        TEST_EXPECT(ctx, (pipe.read(message) && (message.query_async_slot() == index)));
    }
    TEST_EXPECT(ctx, (pipe.writable_count() == 32u));

    host::SModuleLifecycle lifecycle;
    TEST_EXPECT(ctx, lifecycle.initialise(context));
    for (std::uint32_t index = 0u; index < host::k_module_lifecycle_capacity; ++index)
    {
        host::SLifecycleMessage control;
        control.frontier.pods = index;
        TEST_EXPECT(ctx, lifecycle.to_preamble.post(control));
        TEST_EXPECT(ctx, lifecycle.to_host.post(control));
    }
    TEST_EXPECT(ctx, !lifecycle.to_preamble.post({}));
    TEST_EXPECT(ctx, !lifecycle.to_host.post({}));
    for (std::uint32_t index = 0u; index < host::k_module_lifecycle_capacity; ++index)
    {
        host::SLifecycleMessage control;
        TEST_EXPECT(ctx, (lifecycle.to_host.read(control) && (control.frontier.pods == index)));
        TEST_EXPECT(ctx, (lifecycle.to_preamble.read(control) && (control.frontier.pods == index)));
    }
}

void finite_output_turns(tests::TTestContext& ctx)
{
    host::COutputRetryTurn turn;
    constexpr std::uint32_t producers = host::COutputRetryTurn::k_producers;
    constexpr std::uint32_t ready = (1u << producers) - 1u;
    std::uint32_t operation[producers]{};
    std::uint32_t visits[producers][3]{};
    std::uint32_t admissions = 0u;
    for (std::uint32_t tick = 0u; tick < 1000u; ++tick)
    {
        const host::EOutputProducer selected = turn.next(ready);
        if (selected == host::EOutputProducer::count)
        {
            TEST_EXPECT(ctx, (turn.admission_due() && turn.admission_allowed()));
            ++admissions; //  A continually arriving fallback request can enter here.
            turn.admitted_or_examined();
            continue;
        }
        TEST_EXPECT(ctx, !turn.admission_allowed());
        const std::uint32_t allowance = turn.remaining();
        TEST_EXPECT(ctx, ((allowance > 0u) && (allowance <= host::COutputRetryTurn::k_allowance)));
        //  A capacity wake / exhausted outer budget cannot reset this allowance.
        TEST_EXPECT(ctx, (turn.next(ready) == selected));
        TEST_EXPECT(ctx, (turn.remaining() == allowance));
        const std::uint32_t producer = static_cast<std::uint32_t>(selected);
        ++visits[producer][operation[producer]];
        if (++operation[producer] == 3u) operation[producer] = 0u;
        turn.attempted(selected); //  One output per outer pump.
    }
    TEST_EXPECT(ctx, (admissions == 111u));
    for (std::uint32_t producer = 0u; producer < producers; ++producer)
    {
        for (const std::uint32_t count : visits[producer]) TEST_EXPECT(ctx, (count > (500u / (3u * producers))));
    }
    TEST_EXPECT(ctx, (turn.next(0u) == host::EOutputProducer::count));
    TEST_EXPECT(ctx, turn.admission_allowed()); //  Waiting on a later event cannot hold a pause.
    turn.admitted_or_examined();
}

void retained_reply_storage(tests::TTestContext& ctx)
{
    tests::TAllocationFailureFixture allocation;
    memory::CMemoryAllocator allocator{ &allocation, &tests::allocate_with_failure, &tests::deallocate_test_memory };
    memory::CMemoryContext context{ allocator, system_ids::host };
    const threading::CErasedPodMsg value = threading::make_pod_message(123, services::OpenServiceResult{});
    for (const std::uint32_t limit : { 3u, 1024u })
    {
        host::CModulePodPipe pipe{ module_ids::executive };
        host::CRetainedReplies replies{ context, limit };
        TEST_EXPECT(ctx, (replies.publish(pipe, value) == host::EReplyWrite::unavailable));
        TEST_EXPECT(ctx, pipe.initialise(context, 32u));
        for (std::int32_t index = 0; index < 32; ++index)
        {
            TEST_EXPECT(ctx, (replies.publish(pipe, threading::make_pod_message(index, services::OpenServiceResult{})) == host::EReplyWrite::published));
        }
        TEST_EXPECT(ctx, (replies.publish(pipe, value) == host::EReplyWrite::busy));
        TEST_EXPECT(ctx, ((replies.issued() == 32u) && (replies.published() == 32u)));
        {
            host::CRetainedReplies::CDispatch dispatch{ replies, limit };
            TEST_EXPECT(ctx, static_cast<bool>(dispatch));
            TEST_EXPECT(ctx, (replies.reservations() == limit));
            host::CRetainedReplies::CDispatch nested{ replies, 0u };
            TEST_EXPECT(ctx, !nested);
            for (std::uint32_t index = 0u; index < limit; ++index)
            {
                const std::int32_t correlation = static_cast<std::int32_t>(32u + index);
                TEST_EXPECT(ctx, (replies.retain(pipe, threading::make_pod_message(correlation, services::OpenServiceResult{})) == host::EReplyWrite::retained));
            }
            TEST_EXPECT(ctx, ((replies.size() == limit) && (replies.reservations() == 0u)));
        }
        {
            host::CRetainedReplies::CDispatch full{ replies, 1u };
            TEST_EXPECT(ctx, !full);
        }
        {
            host::CRetainedReplies::CDispatch zero_reply{ replies, 0u, false };
            TEST_EXPECT(ctx, static_cast<bool>(zero_reply));
        }
        TEST_EXPECT(ctx, (replies.publish(pipe, {}) == host::EReplyWrite::invalid));
        TEST_EXPECT(ctx, (replies.publish(pipe, value) == host::EReplyWrite::busy));
        TEST_EXPECT(ctx, (replies.issued() == (32u + limit)));
        std::int32_t expected = 0;
        threading::CErasedPodMsg message;
        while (replies.size())
        {
            TEST_EXPECT(ctx, pipe.read(message));
            TEST_EXPECT(ctx, (message.query_async_slot() == expected));
            ++expected;
            std::uint32_t published = UINT32_MAX;
            (void)replies.flush(pipe, 1u, published);
            TEST_EXPECT(ctx, (published == 1u));
        }
        while (pipe.read(message))
        {
            TEST_EXPECT(ctx, (message.query_async_slot() == expected));
            ++expected;
        }
        TEST_EXPECT(ctx, (static_cast<std::uint32_t>(expected) == (32u + limit)));
        TEST_EXPECT(ctx, (replies.idle() && (replies.issued() == replies.published())));
        {
            host::CRetainedReplies::CDispatch unused{ replies, limit };
            TEST_EXPECT(ctx, static_cast<bool>(unused));
            TEST_EXPECT(ctx, (replies.retain(pipe, {}) == host::EReplyWrite::invalid));
            TEST_EXPECT(ctx, (replies.reservations() == limit));
        }
        TEST_EXPECT(ctx, (replies.idle() && (replies.reservations() == 0u)));
        TEST_EXPECT(ctx, (replies.retain(pipe, value) == host::EReplyWrite::lost));
    }
    host::CRetainedReplies refused{ context, 3u };
    allocation.reject_all = true;
    {
        host::CRetainedReplies::CDispatch failed{ refused, 3u };
        TEST_EXPECT(ctx, !failed);
    }
    TEST_EXPECT(ctx, (refused.idle() && (refused.issued() == 0u)));
    allocation.reject_all = false;
    {
        host::CRetainedReplies::CDispatch paused{ refused, 1u, false };
        TEST_EXPECT(ctx, !paused);
    }
    {
        host::CRetainedReplies::CDispatch recovered{ refused, 3u };
        TEST_EXPECT(ctx, static_cast<bool>(recovered));
    }
    TEST_EXPECT(ctx, refused.idle());
}

modules::EExecutionStatus MV_STD_ABI_CALL create_state(const modules::SExecutionContext* const, void** const) noexcept
{
    return modules::EExecutionStatus::success;
}

void execution_boundary(tests::TTestContext& ctx)
{
    modules::SExecutionV1 execution;
    TEST_EXPECT(ctx, execution.is_valid()); //  No-child Host coordinator.
    execution.version = 2u;
    TEST_EXPECT(ctx, !execution.is_valid());
    execution.version = 1u;
    --execution.size;
    TEST_EXPECT(ctx, !execution.is_valid());
    execution.size = sizeof(execution);
    execution.flags = modules::k_execution_native_events;
    TEST_EXPECT(ctx, !execution.is_valid()); //  A coordinator cannot own native events.
    execution.flags = 0u;
    execution.create = &create_state;
    TEST_EXPECT(ctx, !execution.is_valid()); //  A partial callback set is never a coordinator.
    execution.create = nullptr;
    execution.flags = 2u;
    TEST_EXPECT(ctx, !execution.is_valid());
    const modules::CCommunication unbound;
    TEST_EXPECT(ctx, (unbound.submit({}, threading::CErasedPodMsg{}) == modules::ESubmission::invalid));
    TEST_EXPECT(ctx, modules::accepted(modules::ESubmission::published_wake_failed));
    TEST_EXPECT(ctx, !modules::accepted(modules::ESubmission::busy));
    TEST_EXPECT(ctx, !connections::SSource{ connections::SSource::EKind::self }.is_host());
}

//==============================================================================
//  Module execution and dependency probes
//==============================================================================

enum class EIdleCase : std::uint32_t
{
    ordinary, aggregate, decline, failure, malformed, guard, rollback
};

struct SExecutionFixture
{
    EIdleCase mode{ EIdleCase::ordinary };
    platform::threading::COwnerWait device;
    threading::CNotification publication;
    std::atomic<unsigned> phase{};
    std::atomic<bool> drained{};
    unsigned idle_calls{}, services_before_idle{}, inline_runs{}, guard_timeouts{};
    bool device_seen{}, due{}, engine_seen{}, post_stop_service{}, captured{}, discarded{};
    modules::SHostStopEndpoint stop;

    static inline thread_local void* installed{};
    static modules::EBindingResult MV_STD_ABI_CALL provision(void* const value) noexcept
    {
        installed = value;
        return modules::EBindingResult::success;
    }
    static modules::EBindingResult MV_STD_ABI_CALL install_memory(memory::CMemoryContext* const context) noexcept
    {
        (void)memory::set_thread_memory_context(context ? context : test_environment::executive_memory_context());
        return modules::EBindingResult::success;
    }
    static void MV_STD_ABI_CALL inline_work(void* const object) noexcept
    {
        ++*static_cast<unsigned*>(object);
    }

    static modules::EIdleResult MV_STD_ABI_CALL wait(void* const runtime, const std::uint64_t latest,
        platform::threading::SOwnerWaitDiagnostic* const diagnostic) noexcept
    {
        using namespace platform::threading;
        using modules::EIdleResult;
        SExecutionFixture& self = *static_cast<SExecutionFixture*>(runtime);
        const SNativeWakeView engine = self.context->engine_wake;
        const SNativeWakeView local = self.device.borrow();
        std::uint64_t now{};
        ++self.idle_calls;
        if ((query_awake_nanoseconds(now).code != EWaitError::none) ||
            ((latest > now) && ((latest - now) > 250000000u)))
        {
            self.valid_sources = false;
            return EIdleResult::failed;
        }
        self.valid_sources = self.valid_sources && !self.stopping && engine.valid() && (installed == self.context) &&
            (memory::get_ambient_memory_context() == test_environment::executive_memory_context()) &&
            (self.created_on == query_current_thread_id()) && (self.self_count == 100u) &&
            (self.async_count > self.services_before_idle) && !self.stop.request() &&
            (self.copied.submit({}, threading::make_pod_message(42, services::OpenServiceResult{})) == modules::ESubmission::invalid) &&
            (self.context->batch->submit(&inline_work, &self.inline_runs, 1u).status == threading::EBatchSubmission::rejected);
        self.services_before_idle = self.async_count;
        installed = nullptr;
        if (self.mode == EIdleCase::failure)
        {
#if MV_PLATFORM_WINDOWS
            *diagnostic = { EOwnerWaitDomain::win32, EOwnerWaitOperation::wait, 73u };
#else
            *diagnostic = { EOwnerWaitDomain::errno_value, EOwnerWaitOperation::wait, 73u };
#endif
            return EIdleResult::failed;
        }
        if (self.mode == EIdleCase::malformed)
        {
            return static_cast<EIdleResult>(42u);
        }
        if (self.mode == EIdleCase::decline)
        {
            //  A publisher crossing the decline must defeat an indefinite
            //  park even though the next epoch observation would miss it.
            if (self.idle_calls == 1u)
            {
                self.valid_sources = self.valid_sources && self.publication.endpoint().signal() && self.publication.endpoint().signal();
            }
            else self.phase.store(1u, std::memory_order_release);
            return EIdleResult::engine_only;
        }
        //  The last Host capacity wake can precede epoch capture but
        //  follow acknowledgement. Take one fresh cycle after drain.
        if ((self.mode == EIdleCase::guard) && (self.idle_calls == 1u))
        {
            return EIdleResult::resume;
        }
        if (self.due || (self.mode == EIdleCase::guard))
        {
            self.phase.store(1u, std::memory_order_release);
        }
        const std::uint64_t left = (now < latest) ? (latest - now) : 0u;
        if (self.device_seen && !self.due)
        {
            self.valid_sources = self.valid_sources && (left <= 10000000u);
        }
        const int timeout = static_cast<int>((left + 999999u) / 1000000u);
#if MV_PLATFORM_WINDOWS
        const HANDLE handles[]{ engine.handle, local.handle };
        const DWORD result = WaitForMultipleObjects(2u, handles, FALSE, static_cast<DWORD>(timeout));
        const bool device_ready = result == (WAIT_OBJECT_0 + 1u);
        const bool engine_ready = result == WAIT_OBJECT_0;
        const bool elapsed = result == WAIT_TIMEOUT;
#elif MV_PLATFORM_LINUX
        bool device_ready{}, engine_ready{};
        const int result = poll_test_wakes(engine.descriptor, local.descriptor, timeout, engine_ready, device_ready);
        const bool elapsed = result == 0;
#else
        const bool device_ready = false, engine_ready = false, elapsed = false;
#endif
        if (self.mode == EIdleCase::guard)
        {
            self.valid_sources = self.valid_sources && elapsed;
            if (elapsed) ++self.guard_timeouts;
        }
        if (device_ready)
        {
            self.valid_sources = self.valid_sources && !self.device_seen &&
                (self.device.begin_cycle().code == EWaitError::none);
            self.device_seen = true;
        }
        if (elapsed && self.device_seen) self.due = true;
        if (engine_ready && self.due)
        {
            self.engine_seen = true;
            self.captured = true;
        }
        self.valid_sources = self.valid_sources && (engine_ready || device_ready || elapsed);
        return EIdleResult::resume;
    }

    const modules::SExecutionContext* context{ nullptr };
    modules::CCommunication copied;
    std::uint32_t self_count{ 0u }, host_count{ 0u }, async_count{ 0u }, admission_count{ 0u }, destroy_count{ 0u };
    bool stopping{ false }, pending{ false }, valid_sources{ true }, foreign_rejected{ false };
    std::atomic<bool> self_complete{ false };
    platform::threading::CPlatformThreadId created_on, destroyed_on;

    static std::uint32_t MV_STD_ABI_CALL foreign(void* const runtime) noexcept
    {
        SExecutionFixture& self = *static_cast<SExecutionFixture*>(runtime);
        self.foreign_rejected = self.copied.submit({}, threading::make_pod_message(42, services::OpenServiceResult{})) == modules::ESubmission::invalid;
        return 0u;
    }

    static modules::EExecutionStatus MV_STD_ABI_CALL create(const modules::SExecutionContext* const context, void** const runtime) noexcept
    {
        SExecutionFixture& self = *static_cast<SExecutionFixture*>(context->creation_context);
        self.context = context;
        self.created_on = platform::threading::query_current_thread_id();
        self.copied = *context->communication;
        if (context->execution) self.stop = context->execution->stop;
        if (context->engine_wake.valid())
        {
            self.valid_sources = (context->batch->submit(&inline_work, &self.inline_runs, 1u).status ==
                threading::EBatchSubmission::completed_inline);
        }
        *runtime = &self;
        return modules::EExecutionStatus::success;
    }
    static modules::EExecutionStatus MV_STD_ABI_CALL handle(void* const runtime,
        const modules::SInvocation* const invocation, modules::SExecutionProgress* const progress) noexcept
    {
        SExecutionFixture& self = *static_cast<SExecutionFixture*>(runtime);
        const modules::CCommunication& communication = *self.context->communication;
        const threading::CErasedPodMsg message = threading::make_pod_message(42, services::OpenServiceResult{});
        switch (invocation->event)
        {
            case modules::EExecutionEvent::start:
            {
                (void)communication.submit({ modules::SDestination::EKind::self }, message);
                for (std::uint32_t index = 0u; index < 32u; ++index)
                {
                    self.valid_sources = self.valid_sources && modules::accepted(communication.submit({}, message));
                }
                self.pending = communication.submit({}, message) == modules::ESubmission::busy;
                platform::threading::CThread worker;
                if (worker.create(&foreign, &self))
                {
                    self.valid_sources = self.valid_sources && worker.join_and_close();
                }
                else self.valid_sources = false;
                break;
            }
            case modules::EExecutionEvent::message:
            {
                if (invocation->source.kind == connections::SSource::EKind::self)
                {
                    ++self.self_count;
                    self.valid_sources = self.valid_sources && (invocation->source.address == self.context->address) &&
                        (invocation->source.endpoint.value == self.context->endpoint.value);
                    if (self.self_count < 100u)
                    {
                        self.valid_sources = self.valid_sources && modules::accepted(
                            communication.submit({ modules::SDestination::EKind::self }, message));
                    }
                    else
                    {
                        self.self_complete.store(true, std::memory_order_release);
                        (void)self.context->owner_wake.signal();
                    }
                }
                else
                {
                    ++self.host_count;
                    self.valid_sources = self.valid_sources && invocation->source.is_host() &&
                        (invocation->source.address == system_ids::host);
                }
                break;
            }
            case modules::EExecutionEvent::service_async:
            {
                ++self.async_count;
                self.valid_sources = self.valid_sources && !self.captured;
                if (self.pending)
                {
                    const modules::ESubmission posted = communication.submit({}, message);
                    if (modules::accepted(posted)) self.pending = false;
                }
                break;
            }
            case modules::EExecutionEvent::stop:
            {
                self.stopping = true;
                self.discarded = self.captured;
                self.captured = false;
                break;
            }
            case modules::EExecutionEvent::provider_admission_closed:
            {
                ++self.admission_count;
                break;
            }
            default:
            {
                break;
            }
        }
        *progress = {};
        progress->ready = 1u;
        progress->work_complete = self.stopping ? 1u : 0u;
        if (self.stopping && (invocation->event == modules::EExecutionEvent::service_async))
        {
            self.post_stop_service = true;
        }
        if (self.device_seen && !self.due && !self.stopping) progress->next_wake_ns = 10000000u;
        if (self.context->engine_wake.valid())
        {
            //  Idle scenarios start after the last capacity publication.
            progress->work_pending = (!self.stopping && !self.drained.load(std::memory_order_acquire)) ? 1u : 0u;
            installed = nullptr;
            (void)memory::set_thread_memory_context(nullptr);
        }
        return modules::EExecutionStatus::success;
    }
    static modules::EExecutionStatus MV_STD_ABI_CALL destroy(void* const runtime) noexcept
    {
        SExecutionFixture& self = *static_cast<SExecutionFixture*>(runtime);
        ++self.destroy_count;
        self.destroyed_on = platform::threading::query_current_thread_id();
        return modules::EExecutionStatus::success;
    }
    static platform::threading::WaitError clock(void* const context, std::uint64_t& now) noexcept
    {
        now = ++*static_cast<std::uint64_t*>(context);
        return {};
    }
};

struct SDependencyProbe
{
    std::uint32_t successes{}, failures{}, successes_at_failure{};
    std::uint64_t edge{}, provider{};
    bool valid{ true };
    static modules::EExecutionStatus MV_STD_ABI_CALL create(const modules::SExecutionContext* const context,
        void** const runtime) noexcept
    {
        *runtime = context->creation_context;
        return modules::EExecutionStatus::success;
    }
    static modules::EExecutionStatus MV_STD_ABI_CALL handle(void* const runtime, const modules::SInvocation* const invocation,
        modules::SExecutionProgress* const progress) noexcept
    {
        auto& probe = *static_cast<SDependencyProbe*>(runtime);
        modules::ModuleResult result;
        if ((invocation->event == modules::EExecutionEvent::message) && invocation->message->copy_payload_to(result) &&
            (result.notice == modules::EModuleNotice::completed))
        {
            probe.valid &= (result.action == modules::EModuleAction::acquire) && (result.status == modules::EModuleStatus::success) &&
                result.available && result.identity && result.dependency && (!probe.edge || (probe.edge == result.dependency));
            probe.edge = result.dependency;
            probe.provider = result.instance.value;
            ++probe.successes;
        }
        if (invocation->event == modules::EExecutionEvent::dependency_unavailable)
        {
            ++probe.failures;
            probe.successes_at_failure = probe.successes;
            probe.valid &= probe.edge && (probe.edge == invocation->notification.dependency) &&
                (probe.provider == invocation->notification.provider.value) &&
                (invocation->notification.module_status == modules::EModuleStatus::delivery_failed);
        }
        progress->ready = 1u;
        progress->work_complete = invocation->event == modules::EExecutionEvent::stop;
        return modules::EExecutionStatus::success;
    }
    static modules::EExecutionStatus MV_STD_ABI_CALL destroy(void* const) noexcept { return modules::EExecutionStatus::success; }
};

enum class EFailureTiming { before_issue, after_issue, terminal_before_issue, terminal_before_dispatch };

void dependency_delivery(tests::TTestContext& ctx, const host::CModuleInventory& inventory, const EFailureTiming timing,
    const std::uint32_t count)
{
    tests::TAllocationFailureFixture allocation;
    memory::CMemoryAllocator allocator{ &allocation, &tests::allocate_with_failure, &tests::deallocate_test_memory };
    host::CModuleService service{ allocator };
    service.set_inventory(inventory);
    platform::threading::COwnerWait wake;
    TEST_EXPECT(ctx, (wake.initialise().code == platform::threading::EWaitError::none));
    host::SClientRecord client{ module_ids::executive, 81u, nullptr, { 93u } };
    client.owner_wake = wake.endpoint();
    modules::CBoundModule binding;
    modules::SBoundModuleTestAccess::install(binding);
    const modules::SExecutionV1 execution{ sizeof(modules::SExecutionV1), 1u, 0u, &SDependencyProbe::create,
        &SDependencyProbe::handle, &SDependencyProbe::destroy };
    SDependencyProbe probe;
    constexpr auto capacity = threading::transports::TRing<threading::CErasedPodMsg>::k_min_capacity;
    const bool initialised = client.initialise_execution(binding, execution, &probe, capacity, 2u);
    TEST_EXPECT(ctx, initialised);
    if (!initialised) return;
    TEST_EXPECT(ctx, client.preamble->activate());
    client.preamble->process();
    modules::SModuleTransition acquire;
    acquire.action = modules::EModuleAction::acquire;
    acquire.selector = modules::SModuleSelector::by_role(mount_point_ids::rendering);
    for (std::uint32_t i = 0u; i < count; ++i)
    {
        host::CRetainedReplies::CDispatch dispatch{ *client.pending_replies, 2u };
        TEST_EXPECT(ctx, (dispatch && client.reserve_replies(2u)));
        TEST_EXPECT(ctx, service.request(acquire, static_cast<std::int32_t>(i), client, false, false));
    }
    auto* const role = service.role(static_cast<std::uint32_t>(module_ids::rendering_index.raw_value()));
    TEST_EXPECT(ctx, (role && (role->phase == modules::EModulePhase::loading)));
    if (!role) return;
    while (client.pending_replies->available(1u))
    {
        host::CRetainedReplies::CDispatch dispatch{ *client.pending_replies, 1u };
        TEST_EXPECT(ctx, (dispatch && client.reserve_replies(1u)));
        TEST_EXPECT(ctx, client.reply(threading::make_pod_message(20, services::OpenServiceResult{})));
    }
    TEST_EXPECT(ctx, (!client.channel->to_module.writable_count() && (client.pending_replies->size() == 2u)));
    const std::uint64_t before = client.pending_replies->issued();
    const auto& delivery = client.dependencies[module_ids::rendering_index.raw_value()];
    service.activated(*role);
    service.retry_output(client);
    TEST_EXPECT(ctx, ((delivery.unissued == count) && !delivery.issued && (client.pending_replies->issued() == before)));
    if (timing != EFailureTiming::after_issue)
    {
        service.unavailable(role->instance, modules::EModuleStatus::delivery_failed);
        service.withdraw(client);
        service.progress_failures(client);
        TEST_EXPECT(ctx, !client.channel->lifecycle.to_preamble.readable_count());
        client.preamble->process(0u);
        TEST_EXPECT(ctx, (!probe.failures && !probe.successes && service.output_ready(client) &&
            service.protected_provider(role->instance) && (delivery.unissued == count)));
    }
    if (timing != EFailureTiming::terminal_before_issue)
    {
        client.preamble->process();
        client.flush_replies();
        client.preamble->process();
        for (std::uint32_t i = 0u; i < count; ++i)
        {
            service.retry_output(client);
            TEST_EXPECT(ctx, ((delivery.issued == (before + i + 1u)) && (delivery.unissued == (count - i - 1u))));
            if (timing == EFailureTiming::after_issue)
            {
                continue;
            }
            service.progress_failures(client);
            if (delivery.unissued) TEST_EXPECT(ctx, !client.channel->lifecycle.to_preamble.readable_count());
        }
        service.unavailable(role->instance, modules::EModuleStatus::delivery_failed);
        service.progress_failures(client);
        // A zero-budget turn processes private lifecycle input but dispatches no ordinary POD.
        TEST_EXPECT(ctx, (client.channel->lifecycle.to_preamble.readable_count() == 1u));
        client.preamble->process(0u);
        TEST_EXPECT(ctx, (!probe.failures && !probe.successes && !client.channel->lifecycle.to_preamble.readable_count()));
    }
    if ((timing == EFailureTiming::terminal_before_issue) || (timing == EFailureTiming::terminal_before_dispatch))
    {
        client.phase = host::EClientPhase::stopped;
        service.retry_output(client);
        service.depart(client);
        TEST_EXPECT(ctx, (delivery.token && service.protected_provider(role->instance) && !probe.failures && !probe.successes));
        client.terminal_before_drain = client.incoming_drained = true;
        TEST_EXPECT(ctx, client.execution_quiescent());
        service.depart(client);
        TEST_EXPECT(ctx, (!delivery.token && service.protected_provider(role->instance) && !client.reserved_replies));
    }
    else
    {
        client.preamble->process();
        host::SLifecycleMessage control;
        std::uint32_t acknowledged = 0u;
        while (client.channel->read_host_control(control))
        {
            if (control.operation == host::ELifecycle::dependency_acknowledged)
            {
                ++acknowledged;
                service.acknowledge_failure(client, control.notification.dependency);
            }
        }
        service.progress_failures(client);
        TEST_EXPECT(ctx, (probe.valid && (probe.successes == count) && (probe.successes_at_failure == count) &&
            (probe.failures == 1u) && (acknowledged == 1u) && delivery.acknowledged &&
            !client.channel->lifecycle.to_preamble.readable_count() && !client.reserved_replies));
    }
    service.consumer_retired(client.instance);
    TEST_EXPECT(ctx, !service.protected_provider(role->instance));
}

//==============================================================================
//  Preparation under pressure
//==============================================================================

struct SPreparationPressureProbe
{
    modules::CCommunication communication;
    modules::SExecutionV1 child;
    std::uint32_t created{}, controls{};
    threading::CEndpointResources* fail_last_wake{};
    bool overflow{}, published_wake_failure{}, valid{ true };
    static modules::EExecutionStatus MV_STD_ABI_CALL create(const modules::SExecutionContext* const context,
        void** const runtime) noexcept
    {
        auto* const probe = static_cast<SPreparationPressureProbe*>(context->creation_context);
        probe->communication = *context->communication;
        *runtime = probe;
        return modules::EExecutionStatus::success;
    }
    static modules::EExecutionStatus MV_STD_ABI_CALL handle(void* const runtime, const modules::SInvocation* const call,
        modules::SExecutionProgress* const progress) noexcept
    {
        using Kind = modules::SExecutionIntent::EKind;
        auto& probe = *static_cast<SPreparationPressureProbe*>(runtime);
        modules::SExecutionIntent intent;
        if ((call->event == modules::EExecutionEvent::service_async) && !probe.overflow)
        {
            intent.kind = Kind::create_child;
            intent.child = { &probe.child, nullptr, thread_ids::audio };
            while (probe.created < 64u)
            {
                intent.correlation = static_cast<std::int32_t>(probe.created);
                const auto posted = probe.communication.submit(intent);
                if (posted == modules::ESubmission::busy)
                {
                    break;
                }
                if (!modules::accepted(posted))
                {
                    return modules::EExecutionStatus::failed;
                }
                ++probe.created;
            }
            if (probe.created == 64u)
            {
                intent.correlation = 64;
                probe.overflow = probe.communication.submit(intent) == modules::ESubmission::busy;
                probe.valid &= probe.overflow;
            }
        }
        if (call->event == modules::EExecutionEvent::prepare_shutdown)
        {
            for (const Kind kind : { Kind::prepare_child, Kind::stop_child })
            {
                for (const std::uint64_t endpoint : { 11u, 12u })
                {
                    intent.kind = kind;
                    intent.endpoint = { endpoint };
                    intent.correlation = static_cast<std::int32_t>(100u + probe.controls);
                    if (probe.fail_last_wake && (kind == Kind::stop_child) && (endpoint == 12u))
                    {
                        probe.fail_last_wake->owner_wake = {};
                    }
                    const auto status = probe.communication.submit(intent);
                    if (!modules::accepted(status)) probe.valid = false;
                    if (status == modules::ESubmission::published_wake_failed) probe.published_wake_failure = true;
                    ++probe.controls;
                }
            }
            progress->preparation = call->notification.preparation;
            progress->disposition = modules::EPreparationDisposition::pending;
        }
        progress->ready = 1u;
        progress->work_pending = !probe.overflow;
        return modules::EExecutionStatus::success;
    }
};

void preparation_capacity(tests::TTestContext& ctx, const bool fail_wake)
{
    platform::threading::COwnerWait wake;
    TEST_EXPECT(ctx, (wake.initialise().code == platform::threading::EWaitError::none));
    host::SClientRecord client{ module_ids::audio, 81u, nullptr, { 93u } };
    client.owner_wake = wake.endpoint();
    modules::CBoundModule binding;
    modules::SBoundModuleTestAccess::install(binding);
    SPreparationPressureProbe probe;
    probe.child = { sizeof(modules::SExecutionV1), 1u, 0u, &SPreparationPressureProbe::create,
        &SPreparationPressureProbe::handle, &SDependencyProbe::destroy };
    TEST_EXPECT(ctx, client.initialise_execution(binding, probe.child, &probe));
    if (!client.preamble) return;
    if (fail_wake) probe.fail_last_wake = client.endpoint;
    TEST_EXPECT(ctx, client.preamble->activate());
    unsigned creations{};
    for (unsigned turn = 0u; turn < 8u; ++turn)
    {
        client.preamble->process();
        host::SLifecycleMessage message;
        while (client.channel->read_host_control(message))
        {
            if (message.operation == host::ELifecycle::create_child) ++creations;
        }
    }
    TEST_EXPECT(ctx, (probe.valid && probe.overflow && (creations == 64u)));
    host::SLifecycleMessage prepare;
    prepare.operation = host::ELifecycle::prepare_shutdown;
    prepare.notification.preparation = 19u;
    prepare.notification.first = client.identity;
    prepare.notification.instance = client.instance;
    TEST_EXPECT(ctx, client.channel->host_control(prepare));
    client.preamble->process();
    unsigned preparations{}, stops{};
    host::SLifecycleMessage message;
    while (client.channel->read_host_control(message))
    {
        if (message.operation == host::ELifecycle::prepare_child) ++preparations;
        if (message.operation == host::ELifecycle::stop_child) ++stops;
        TEST_EXPECT(ctx, (message.operation != host::ELifecycle::prepared));
    }
    TEST_EXPECT(ctx, (probe.valid && (probe.controls == 4u) && (preparations == 2u) && (stops == 2u)));
    TEST_EXPECT(ctx, (probe.published_wake_failure == fail_wake));
    const auto failure = client.endpoint->failure.load(std::memory_order_acquire);
    TEST_EXPECT(ctx, (failure == (fail_wake ? threading::EEndpointFailure::wake_failed : threading::EEndpointFailure::none)));
}

void lost_binding_job(tests::TTestContext& ctx, const host::CModuleInventory& inventory, filesystem_image::CImage& image)
{
    tests::TAllocationFailureFixture allocation;
    memory::CMemoryAllocator allocator{ &allocation, &tests::allocate_with_failure, &tests::deallocate_test_memory };
    host::CModuleService service{ allocator };
    service.set_inventory(inventory);
    service.set_filesystem(image);
    TEST_EXPECT(ctx, service.bootstrap());
    auto* const role = service.role(static_cast<std::uint32_t>(module_ids::executive_index.raw_value()));
    if (!role) return;
    const auto instance = role->instance;
    const auto* const selection = role->installed;
    const threading::ThreadConfig config{ thread_ids::bg_file_io, module_ids::executable };
    threading::CThreadPackage worker{ config, {} };
    TEST_EXPECT(ctx, worker.resources().host_to_worker_msgs.initialise(32u));
    service.dispatch(*role, worker, nullptr);
    TEST_EXPECT(ctx, service.is_in_flight());
    threading::CErasedPodMsg queued;
    TEST_EXPECT(ctx, worker.resources().host_to_worker_msgs.read(queued));
    // The worker accepted the exact binding job but left without returning its result.
    service.worker_lost();
    TEST_EXPECT(ctx, (service.failed() && !service.is_in_flight() &&
        (role->phase == modules::EModulePhase::retained_failure) && (role->failure == modules::EModuleStatus::unload_failed)));
    TEST_EXPECT(ctx, ((role->instance.value == instance.value) && (role->installed == selection) &&
        !role->successor && !role->successor_instance.value));
}

void observation_rearming(tests::TTestContext& ctx, const host::CModuleInventory& inventory)
{
    tests::TAllocationFailureFixture allocation;
    memory::CMemoryAllocator allocator{ &allocation, &tests::allocate_with_failure, &tests::deallocate_test_memory };
    host::CModuleService service{ allocator };
    service.set_inventory(inventory);
    platform::threading::COwnerWait wake;
    TEST_EXPECT(ctx, (wake.initialise().code == platform::threading::EWaitError::none));
    host::SClientRecord observer{ module_ids::audio, 89u, nullptr, { 92u } };
    observer.owner_wake = wake.endpoint();
    modules::CBoundModule binding;
    modules::SBoundModuleTestAccess::install(binding);
    modules::SExecutionV1 execution;
    TEST_EXPECT(ctx, observer.initialise_execution(binding, execution));
    if (!observer.pending_replies) return;
    const auto request = [&](const std::int32_t slot, const auto& value)
    {
        host::CRetainedReplies::CDispatch dispatch{ *observer.pending_replies, 1u };
        TEST_EXPECT(ctx, (dispatch && observer.reserve_replies(1u)));
        TEST_EXPECT(ctx, service.observe(threading::make_pod_message(slot, value), observer, false));
    };
    const auto snapshot = [&](const std::int32_t slot, const std::uint64_t revision)
    {
        threading::CErasedPodMsg message;
        modules::ModuleStateResult result;
        std::uint32_t rows{};
        for (std::uint32_t index = 0u; index < module_ids::k_count; ++index)
        {
            service.retry_output(observer);
            const bool received = observer.channel->read_preamble_pod(message);
            TEST_EXPECT(ctx, (received && (message.query_async_slot() == slot)));
            if (!received) break;
            modules::ModuleStateRow row;
            if (message.copy_payload_to(row))
            {
                TEST_EXPECT(ctx, ((row.revision == revision) && (row.module != module_ids::executable)));
                ++rows;
            }
            else
            {
                TEST_EXPECT(ctx, (message.copy_payload_to(result) && (result.revision == revision) &&
                    (result.rows == rows) && (rows == (module_ids::k_count - 1u))));
            }
        }
        return result.subscription;
    };
    const std::uint64_t initial = service.revision();
    request(10, modules::SubscribeModuleState{});
    TEST_EXPECT(ctx, service.bootstrap());
    const auto token = snapshot(10, initial);
    TEST_EXPECT(ctx, token);
    service.retry_output(observer);  // Leave the notice in ordinary transport.
    const std::uint64_t unread = service.revision();
    auto* const role = service.role(static_cast<std::uint32_t>(module_ids::executive_index.raw_value()));
    if (!role) return;
    service.phase(*role, modules::EModulePhase::activating);
    const std::uint64_t newer = service.revision();
    request(11, modules::ReadModuleState{ token, 0u });
    threading::CErasedPodMsg message;
    modules::ModuleStateChanged notice;
    TEST_EXPECT(ctx, (observer.channel->read_preamble_pod(message) && message.copy_payload_to(notice) &&
        (notice.subscription == token) && (notice.revision == unread)));
    TEST_EXPECT(ctx, (snapshot(11, newer) == token));
    service.phase(*role, modules::EModulePhase::ready);
    request(12, modules::ReadModuleState{ token, newer });
    TEST_EXPECT(ctx, (snapshot(12, service.revision()) == token));
    service.phase(*role, modules::EModulePhase::preparing);
    TEST_EXPECT(ctx, !service.output_ready(observer));  // A snapshot revision cannot acknowledge unread.
    const auto acknowledged_at = service.revision();
    request(13, modules::ReadModuleState{ token, unread });
    service.phase(*role, modules::EModulePhase::stopping);
    TEST_EXPECT(ctx, (snapshot(13, acknowledged_at) == token));
    service.retry_output(observer);
    TEST_EXPECT(ctx, (observer.channel->read_preamble_pod(message) && message.copy_payload_to(notice) &&
        (notice.subscription == token) && (notice.revision == service.revision())));
    TEST_EXPECT(ctx, !service.output_ready(observer));
    request(14, modules::UnsubscribeModuleState{ token });
    service.retry_output(observer);
    modules::ModuleStateResult withdrawn;
    TEST_EXPECT(ctx, (observer.channel->read_preamble_pod(message) && message.copy_payload_to(withdrawn) &&
        (withdrawn.status == modules::EModuleStatus::success) && (withdrawn.subscription == token) && !observer.reserved_replies));
    service.phase(*role, modules::EModulePhase::unloading);
    TEST_EXPECT(ctx, !service.output_ready(observer));
}

void common_dispatch_and_frontiers(tests::TTestContext& ctx)
{
    platform::threading::COwnerWait wake;
    TEST_EXPECT(ctx, (wake.initialise().code == platform::threading::EWaitError::none));
    threading::CEndpointResources resources{ module_ids::executable, module_ids::executive, thread_ids::host };
    resources.identity = { 581u };
    resources.instance = { 991u };
    resources.owner_wake = wake.endpoint();
    host::CModuleChannel channel{ resources };
    TEST_EXPECT(ctx, channel.initialise(*memory::get_ambient_memory_context(), 32u, 32u));
    TEST_EXPECT(ctx, resources.worker_to_host_owned_msgs.initialise(32u));
    modules::CBoundModule binding;
    modules::SBoundModuleTestAccess::install(binding);
    modules::SExecutionV1 execution;
    execution.create = &SExecutionFixture::create;
    execution.handle = &SExecutionFixture::handle;
    execution.destroy = &SExecutionFixture::destroy;
    SExecutionFixture state;
    std::uint64_t ticks = 0u;
    {
        host::CModulePreamble preamble{ resources, channel, binding, execution, *memory::get_ambient_memory_context(),
            &state, { &ticks, &SExecutionFixture::clock } };
        TEST_EXPECT(ctx, preamble.activate());
        preamble.process();
        TEST_EXPECT(ctx, ((state.self_count == 64u) && (state.async_count == 3u)));
        TEST_EXPECT(ctx, (state.foreign_rejected && state.valid_sources && state.pending));
        TEST_EXPECT(ctx, (resources.published_pods == 32u));
        TEST_EXPECT(ctx, (state.copied.submit({}, threading::make_pod_message(42, services::OpenServiceResult{})) == modules::ESubmission::invalid));
        preamble.process();
        TEST_EXPECT(ctx, ((state.self_count == 100u) && !preamble.work_pending()));
        std::uint64_t diagnostic_wait = UINT64_MAX;
        preamble.limit_wait(diagnostic_wait);
        TEST_EXPECT(ctx, ((diagnostic_wait != 0u) && (diagnostic_wait <= host::CPressureDiagnostic::k_threshold_ns)));
        ticks += host::CPressureDiagnostic::k_threshold_ns;
        TEST_EXPECT(ctx, preamble.work_pending()); //  A parked full pipe gets a bounded diagnostic turn.
        preamble.process(0u);
        TEST_EXPECT(ctx, (!preamble.failed() && state.pending && !preamble.work_pending()));
        diagnostic_wait = UINT64_MAX;
        preamble.limit_wait(diagnostic_wait);
        TEST_EXPECT(ctx, ((diagnostic_wait > host::CPressureDiagnostic::k_threshold_ns) &&
            (diagnostic_wait <= host::CPressureDiagnostic::k_repeat_ns)));
        threading::CErasedPodMsg message;
        TEST_EXPECT(ctx, channel.read_host_pod(message));
        TEST_EXPECT(ctx, preamble.work_pending());
        preamble.process(0u);
        TEST_EXPECT(ctx, (!state.pending && (resources.published_pods == 33u)));
        TEST_EXPECT(ctx, !preamble.work_pending());
        diagnostic_wait = UINT64_MAX;
        preamble.limit_wait(diagnostic_wait);
        TEST_EXPECT(ctx, (diagnostic_wait == UINT64_MAX));

        host::SLifecycleMessage control;
        while (channel.read_host_control(control)) {}
        preamble.request_stop(modules::EExecutionStop::requested);
        preamble.process();
        TEST_EXPECT(ctx, state.stopping);
        bool closed = false;
        while (channel.read_host_control(control))
        {
            if (control.operation == host::ELifecycle::close_provider_admission)
            {
                closed = true;
                TEST_EXPECT(ctx, (control.frontier.pods == 33u));
            }
            TEST_EXPECT(ctx, (control.operation != host::ELifecycle::seal));
        }
        TEST_EXPECT(ctx, closed);
        control = {};
        control.operation = host::ELifecycle::provider_admission_closed;
        control.frontier.host_output = 2u;
        TEST_EXPECT(ctx, channel.host_control(control));
        preamble.process();
        TEST_EXPECT(ctx, ((state.admission_count == 0u) && !preamble.destroyed() && !preamble.work_pending()));
        TEST_EXPECT(ctx, (channel.to_module.post(threading::make_pod_message(3, services::OpenServiceResult{})) == host::EModulePipePost::published));
        preamble.process();
        TEST_EXPECT(ctx, ((state.host_count == 1u) && (state.admission_count == 0u)));
        TEST_EXPECT(ctx, (channel.to_module.post(threading::make_pod_message(4, services::OpenServiceResult{})) == host::EModulePipePost::published));
        preamble.process();
        TEST_EXPECT(ctx, ((state.host_count == 2u) && (state.admission_count == 1u)));
        bool sealed = false;
        while (channel.read_host_control(control))
        {
            if (control.operation == host::ELifecycle::seal)
            {
                sealed = true;
                TEST_EXPECT(ctx, ((control.frontier.pods == 33u) && (control.frontier.owners == 0u)));
            }
        }
        TEST_EXPECT(ctx, (sealed && !preamble.destroyed()));
        control = {};
        control.operation = host::ELifecycle::sealed;
        TEST_EXPECT(ctx, channel.host_control(control));
        preamble.process();
        TEST_EXPECT(ctx, (preamble.destroyed() && (state.destroy_count == 1u) && !preamble.failed()));
    }
    TEST_EXPECT(ctx, (state.copied.submit({}, threading::make_pod_message(42, services::OpenServiceResult{})) == modules::ESubmission::invalid));
}

struct SNotificationBudgetProbe
{
    const std::uint32_t request_count;
    const modules::SExecutionContext* context{};
    std::uint32_t notifications{}, services{}, notices_at_completion{};
    bool received{}, batch_executed{};

    static modules::EExecutionStatus MV_STD_ABI_CALL create(const modules::SExecutionContext* const context,
        void** const runtime) noexcept
    {
        SNotificationBudgetProbe& self = *static_cast<SNotificationBudgetProbe*>(context->creation_context);
        self.context = context;
        *runtime = &self;
        return modules::EExecutionStatus::success;
    }

    static modules::EExecutionStatus MV_STD_ABI_CALL destroy(void* const) noexcept
    {
        return modules::EExecutionStatus::success;
    }

    static modules::EExecutionStatus MV_STD_ABI_CALL handle(void* const runtime,
        const modules::SInvocation* const invocation, modules::SExecutionProgress* const progress) noexcept
    {
        using EEvent = modules::EExecutionEvent;
        using EIntent = modules::SExecutionIntent::EKind;
        using EStatus = modules::EExecutionStatus;
        SNotificationBudgetProbe& self = *static_cast<SNotificationBudgetProbe*>(runtime);
        *progress = {};
        if (invocation->event == EEvent::start)
        {
            for (std::uint32_t index = 0u; index < self.request_count; ++index)
            {
                modules::SExecutionIntent intent;
                //  Participation can be outstanding alongside a full request table.
                intent.kind = (index == 64u) ? EIntent::participate : EIntent::connect;
                intent.correlation = static_cast<std::int32_t>(index);
                if (!modules::accepted(self.context->communication->submit(intent)))
                {
                    return EStatus::failed;
                }
            }
            const threading::SBatchSubmission batch = self.context->batch->submit(&execute_batch, &self.batch_executed, 1u);
            if (batch.status != threading::EBatchSubmission::queued)
            {
                return EStatus::failed;
            }
        }
        else if ((invocation->event == EEvent::connection_result) || (invocation->event == EEvent::participation))
        {
            ++self.notifications;
        }
        else if (invocation->event == EEvent::service_async)
        {
            ++self.services;
            threading::SBatchResponse response;
            if (self.context->batch->receive(response))
            {
                self.received = (response.correlation == 1u) && (response.completion == threading::EBatchCompletion::executed) &&
                    self.batch_executed;
                self.notices_at_completion = self.notifications;
            }
        }
        return EStatus::success;
    }

    static void MV_STD_ABI_CALL execute_batch(void* const object) noexcept
    {
        *static_cast<bool*>(object) = true;
    }

    static bool complete_batch(threading::SBatchShared& shared) noexcept
    {
        threading::transports::TAcquiredArenaSlot<threading::SBatchWork, threading::k_batch_channel_capacity> work{ shared.work };
        if (!work) return false;
        const threading::SBatchWork item = *work;
        if (!work.recycle()) return false;
        item.function(item.object);
        return item.requester->complete({ item.correlation, threading::EBatchCompletion::executed });
    }
};

void notification_budget_keeps_batch_runnable(tests::TTestContext& ctx, const std::uint32_t request_count,
    const char* const case_name)
{
    platform::threading::COwnerWait wake;
    TEST_EXPECT(ctx, (wake.initialise().code == platform::threading::EWaitError::none));
    threading::CThreadResources resources{ module_ids::executable, module_ids::executable, thread_ids::executive, {} };
    resources.identity = { 583u };
    resources.instance = { 993u };
    resources.owner_wake = wake.endpoint();
    threading::SBatchShared shared;
    shared.owner_wake = wake.endpoint();
    shared.runner_count = 1u;
    threading::CBatchClient client{ shared, resources.control_state, resources.wait_predicate, module_ids::executable, &shared };
    resources.batch_client = &client;
    host::CModuleChannel channel{ resources };
    memory::CMemoryContext& memory = *memory::get_ambient_memory_context();
    TEST_EXPECT(ctx, channel.initialise(memory, 32u));
    modules::CBoundModule binding;
    modules::SBoundModuleTestAccess::install(binding);
    modules::SExecutionV1 execution;
    execution.create = &SNotificationBudgetProbe::create;
    execution.handle = &SNotificationBudgetProbe::handle;
    execution.destroy = &SNotificationBudgetProbe::destroy;
    SNotificationBudgetProbe state{ request_count };
    std::uint64_t ticks = 0u;
    host::CModulePreamble preamble{ resources, channel, binding, execution, memory, &state, { &ticks, &SExecutionFixture::clock } };
    TEST_EXPECT(ctx, shared.wake.acquire_control());
    TEST_EXPECT(ctx, resources.wait_predicate.acquire_control());
    resources.wait_target = &resources.wait_predicate;
    TEST_EXPECT(ctx, preamble.activate());
    preamble.process();
    TEST_EXPECT(ctx, (!preamble.failed() && (client.outstanding() == 1u)));
    state.services = 0u;

    std::uint32_t replies = 0u;
    host::SLifecycleMessage request;
    while (channel.read_host_control(request))
    {
        host::SLifecycleMessage reply;
        reply.correlation = request.correlation;
        reply.operation = (request.operation == host::ELifecycle::participate) ?
            host::ELifecycle::participated : host::ELifecycle::connection_result;
        if (reply.operation == host::ELifecycle::participated)
        {
            reply.notification.connection_status = connections::EStatus::success;
        }
        TEST_EXPECT(ctx, channel.host_control(reply));
        ++replies;
    }
    TEST_EXPECT(ctx, (replies == request_count));
    const std::uint32_t before_completion = resources.wait_predicate.get_word();
    TEST_EXPECT(ctx, SNotificationBudgetProbe::complete_batch(shared));

    //  Follow the serviced driver's park decision with the wake already observed.
    //  Drive another turn only when the preamble reports runnable work.
    const std::uint32_t epoch = resources.wait_predicate.get_word();
    TEST_EXPECT(ctx, (epoch != before_completion));
    bool pending = true;
    for (std::uint32_t turn = 0u; (turn < 3u) && pending; ++turn)
    {
        const std::uint32_t before = state.notifications;
        preamble.process();
        TEST_CASE_EXPECT_TRUE(ctx, case_name, ((state.notifications - before) <= 64u));
        pending = preamble.work_pending();
    }
    std::uint64_t remaining = UINT64_MAX;
    preamble.limit_wait(remaining);
    TEST_CASE_EXPECT_TRUE(ctx, case_name, ((resources.wait_predicate.get_word() == epoch) && (remaining == UINT64_MAX)));
    TEST_CASE_EXPECT_TRUE(ctx, case_name, ((state.notifications == request_count) && !preamble.failed()));
    TEST_CASE_EXPECT_TRUE(ctx, case_name, (state.received && (state.notices_at_completion == request_count)));
    TEST_CASE_EXPECT_TRUE(ctx, case_name, ((state.services == 1u) && (client.outstanding() == 0u) && !pending));
    resources.wait_predicate.release_control();
    shared.wake.release_control();
}

//==============================================================================
//  Peer execution
//==============================================================================

class CPeerExecution
{
public:
    modules::CCommunication communication;
    system_ids::id_type address{}, peer{};
    connections::SToken token;
    connections::EStatus result{ connections::EStatus::busy };
    bool participated{ false }, participation_sent{ false }, request{ false }, requested{ false };
    bool active{ false }, pause_input{ false }, close{ false }, closing{ false }, hold{ false }, quiescent{ false };
    bool stopping{ false }, valid{ true }, send_on_available{ false };
    bool allow_host{ false };
    module_ids::id_type test_module{};
    std::atomic<bool> test_start{ false }, test_done{ false };
    bool test_sent{ false };
    const threading::CErasedPodMsg* outgoing{ nullptr };
    threading::CErasedPodMsg* observations{ nullptr };
    std::uint32_t observation_capacity{ 0u };
    platform::threading::CPlatformThreadId created_on, destroyed_on;
    std::uint32_t received{ 0u }, retired{ 0u }, send_count{ 0u }, destroyed{ 0u };

    void handle(const modules::SInvocation& invocation, modules::SExecutionProgress& progress) noexcept
    {
        using EEvent = modules::EExecutionEvent;
        using EKind = modules::SExecutionIntent::EKind;
        modules::SExecutionIntent intent;
        intent.connection = invocation.notification.connection;
        switch (invocation.event)
        {
            case EEvent::start:
            case EEvent::service_async:
            {
                if (!participation_sent)
                {
                    intent.kind = EKind::participate;
                    intent.correlation = 0;
                    participation_sent = modules::accepted(communication.submit(intent));
                }
                if (test_start.load(std::memory_order_acquire)) request = true;
                if (request && participated && !requested)
                {
                    intent.kind = EKind::connect;
                    intent.correlation = 1;
                    intent.first = address;
                    intent.second = peer;
                    requested = modules::accepted(communication.submit(intent));
                }
                if (active && module_ids::ops::is_valid_id(test_module) && !test_sent)
                {
                    test_sent = modules::accepted(communication.submit({ modules::SDestination::EKind::connection, {}, token },
                        threading::make_pod_message(77, modules::RunTestsRequest{ test_module })));
                }
                if (active && outgoing)
                {
                    const modules::ESubmission status = communication.submit({ modules::SDestination::EKind::connection, {}, token }, *outgoing);
                    if (modules::accepted(status)) outgoing = nullptr;
                    else valid = valid && (status == modules::ESubmission::busy);
                }
                for (std::uint32_t count = 0u; active && send_count && (count < 100u); ++count)
                {
                    const modules::ESubmission sent = communication.submit({ modules::SDestination::EKind::connection, {}, token },
                        threading::make_pod_message(7, services::OpenServiceResult{}));
                    if (sent == modules::ESubmission::busy)
                    {
                        break;
                    }
                    valid = valid && modules::accepted(sent);
                    --send_count;
                }
                if (close)
                {
                    intent.kind = EKind::close_connection;
                    intent.connection = token;
                    if (modules::accepted(communication.submit(intent))) close = false;
                }
                break;
            }
            case EEvent::participation:
            {
                participated = invocation.notification.connection_status == connections::EStatus::success;
                break;
            }
            case EEvent::connection_offered:
            {
                token = invocation.notification.connection;
                intent.kind = EKind::consent;
                intent.decision = connections::EStatus::success;
                valid = valid && modules::accepted(communication.submit(intent));
                break;
            }
            case EEvent::connection_available:
            {
                active = true;
                if (send_on_available)
                {
                    valid = valid && modules::accepted(communication.submit({ modules::SDestination::EKind::connection, {}, token },
                        threading::make_pod_message(6, services::OpenServiceResult{})));
                }
                break;
            }
            case EEvent::message:
            {
                if (allow_host && invocation.source.is_host())
                {
                    break;
                }
                valid = valid && active && (invocation.source.kind == connections::SSource::EKind::direct) &&
                    (invocation.source.address == peer) && (invocation.source.connection.value == token.value);
                ++received;
                if (observations)
                {
                    if (received <= observation_capacity) observations[received - 1u] = *invocation.message;
                    else valid = false;
                }
                if (module_ids::ops::is_valid_id(test_module))
                {
                    modules::RunTestsResult tested;
                    valid = valid && invocation.message && invocation.message->copy_payload_to(tested) &&
                        (invocation.message->query_async_slot() == 77) && (tested.module == test_module) &&
                        (tested.status == modules::ETestRunStatus::success) && (tested.passed == 23u) &&
                        (tested.failed == 0u) && (tested.skipped == 0u);
                    test_done.store(true, std::memory_order_release);
                }
                break;
            }
            case EEvent::connection_result:
            {
                result = invocation.notification.connection_status;
                break;
            }
            case EEvent::connection_closing:
            {
                active = false;
                closing = true;
                send_count = 0u;
                break;
            }
            case EEvent::connection_retired:
            {
                ++retired;
                break;
            }
            case EEvent::stop:
            {
                stopping = true;
                break;
            }
            default:
            {
                break;
            }
        }
        if (closing && !hold && !quiescent)
        {
            intent.kind = EKind::connection_quiescent;
            intent.connection = token;
            quiescent = modules::accepted(communication.submit(intent));
        }
        progress = {};
        progress.ready = participated ? 1u : 0u;
        progress.direct_input = pause_input ? 0u : 1u;
        progress.work_complete = stopping ? 1u : 0u;
    }

    static modules::EExecutionStatus MV_STD_ABI_CALL create(const modules::SExecutionContext* const context,
        void** const runtime) noexcept
    {
        CPeerExecution& self = *static_cast<CPeerExecution*>(context->creation_context);
        self.communication = *context->communication;
        self.address = context->address;
        self.created_on = platform::threading::query_current_thread_id();
        *runtime = &self;
        return modules::EExecutionStatus::success;
    }
    static modules::EExecutionStatus MV_STD_ABI_CALL dispatch(void* const runtime, const modules::SInvocation* const invocation,
        modules::SExecutionProgress* const progress) noexcept
    {
        static_cast<CPeerExecution*>(runtime)->handle(*invocation, *progress);
        return modules::EExecutionStatus::success;
    }
    static modules::EExecutionStatus MV_STD_ABI_CALL destroy(void* const runtime) noexcept
    {
        CPeerExecution& self = *static_cast<CPeerExecution*>(runtime);
        ++self.destroyed;
        self.destroyed_on = platform::threading::query_current_thread_id();
        return modules::EExecutionStatus::success;
    }
};

void standard_coordinator_controls(tests::TTestContext& ctx)
{
    // Host is the only producer of these private records. The fixture controls
    // that boundary without launching a child thread.
    for (unsigned scenario = 0u; scenario < 12u; ++scenario)
    {
        platform::threading::COwnerWait wake;
        TEST_EXPECT(ctx, (wake.initialise().code == platform::threading::EWaitError::none));
        threading::SModuleEndpointState module;
        threading::CEndpointResources resources{ module_ids::executable, module_ids::audio, thread_ids::host };
        resources.identity = { 751u };
        resources.instance = { 851u };
        resources.owner_wake = wake.endpoint();
        resources.module_state = &module;
        host::CModuleChannel channel{ resources };
        TEST_EXPECT(ctx, channel.initialise(*memory::get_ambient_memory_context(), 32u, 32u));
        modules::CBoundModule binding;
        modules::SBoundModuleTestAccess::install(binding);
        modules::SExecutionV1 child_execution;
        child_execution.create = &CPeerExecution::create;
        child_execution.handle = &CPeerExecution::dispatch;
        child_execution.destroy = &CPeerExecution::destroy;
        if (!scenario) child_execution.wait = &SExecutionFixture::wait;
        const modules::SChildExecution child{ &child_execution, nullptr, thread_ids::audio };
        modules::SExecutionV1 execution;
        execution.initial_child = &child;
        host::CModulePreamble preamble{ resources, channel, binding, execution, *memory::get_ambient_memory_context() };
        TEST_EXPECT(ctx, preamble.activate());
        preamble.process();
        host::SLifecycleMessage request;
        TEST_EXPECT(ctx, (channel.read_host_control(request) && (request.operation == host::ELifecycle::create_child) &&
            (request.correlation == 0) && (request.child.descriptor == &child_execution)));
        TEST_EXPECT(ctx, (!channel.read_host_control(request) && !preamble.ready()));
        unsigned stops = 0u, readiness = 0u, seals = 0u, closures = 0u;
        const auto post = [&](const host::ELifecycle operation, const std::uint64_t endpoint = 951u,
            const services::EServiceStatus status = services::EServiceStatus::success)
        {
            host::SLifecycleMessage message;
            message.operation = operation;
            message.correlation = 0;
            message.notification.first = { endpoint };
            message.notification.status = status;
            TEST_EXPECT(ctx, channel.host_control(message));
        };
        const auto controls = [&]()
        {
            host::SLifecycleMessage message;
            while (channel.read_host_control(message))
            {
                host::SLifecycleMessage response;
                switch (message.operation)
                {
                    case host::ELifecycle::stop_child:
                    {
                        ++stops;
                        TEST_EXPECT(ctx, (message.notification.first.value == 951u));
                        response.operation = host::ELifecycle::child_stop_result;
                        response.correlation = message.correlation;
                        response.notification = message.notification;
                        TEST_EXPECT(ctx, channel.host_control(response));
                        break;
                    }
                    case host::ELifecycle::close_provider_admission:
                    {
                        ++closures;
                        response.operation = host::ELifecycle::provider_admission_closed;
                        TEST_EXPECT(ctx, channel.host_control(response));
                        break;
                    }
                    case host::ELifecycle::seal:
                    {
                        ++seals;
                        response.operation = host::ELifecycle::sealed;
                        TEST_EXPECT(ctx, channel.host_control(response));
                        break;
                    }
                    case host::ELifecycle::ready:
                    {
                        ++readiness;
                        break;
                    }
                    case host::ELifecycle::stop_module:
                    {
                        break;
                    }
                    default:
                    {
                        TEST_EXPECT(ctx, false);
                        break;
                    }
                }
            }
        };
        const bool creation_failed = (scenario == 3u) || (scenario == 7u);
        const bool invalid = (scenario == 2u) || (scenario >= 8u);
        if ((scenario == 6u) || (scenario == 7u))
        {
            preamble.request_stop(modules::EExecutionStop::requested);
            preamble.process();
            controls();
            TEST_EXPECT(ctx, (!stops && !seals && !preamble.destroyed()));
        }
        if (scenario == 8u)
        {
            post(host::ELifecycle::child_ready);
            preamble.process();
            TEST_EXPECT(ctx, (preamble.failed() && !preamble.ready()));
        }
        post(host::ELifecycle::child_created, creation_failed ? 0u : 951u,
            creation_failed ? services::EServiceStatus::native_failure : services::EServiceStatus::success);
        if (scenario != 1u) preamble.process();
        TEST_EXPECT(ctx, !preamble.ready());
        if (scenario == 4u) post(host::ELifecycle::child_ended);
        if (scenario == 5u) module.stopping.store(1u, std::memory_order_release);
        if ((scenario <= 5u) && !creation_failed)
        {
            post(host::ELifecycle::child_ready, (scenario == 2u) ? 952u : 951u);
        }
        if (scenario == 9u) post(host::ELifecycle::child_created);
        if (scenario == 10u) post(host::ELifecycle::child_ended, 952u);
        if (scenario == 11u) post(host::ELifecycle::child_retired, 952u);
        preamble.process();
        controls();
        TEST_EXPECT(ctx, (preamble.ready() == (scenario <= 1u)));
        TEST_EXPECT(ctx, (preamble.failed() == (invalid || (scenario == 3u))));
        preamble.request_stop(modules::EExecutionStop::requested);
        preamble.process();
        controls();
        if (!creation_failed)
        {
            TEST_EXPECT(ctx, (!seals && !preamble.destroyed()));
            if (scenario != 4u) post(host::ELifecycle::child_ended);
            post(host::ELifecycle::child_retired);
        }
        for (unsigned turn = 0u; turn < 8u; ++turn)
        {
            preamble.process();
            controls();
        }
        TEST_EXPECT(ctx, (preamble.destroyed() && (seals == 1u) && (closures == 1u)));
        TEST_EXPECT(ctx, (readiness == ((scenario <= 1u) ? 1u : 0u)));
        TEST_EXPECT(ctx, (stops == ((creation_failed || (scenario == 4u)) ? 0u : 1u)));
    }
}

void rejected_child_contracts(tests::TTestContext& ctx)
{
    for (unsigned fault = 0u; fault < 5u; ++fault)
    {
        platform::threading::COwnerWait wake;
        TEST_EXPECT(ctx, (wake.initialise().code == platform::threading::EWaitError::none));
        threading::SModuleEndpointState module;
        threading::CEndpointResources resources{ module_ids::executable, module_ids::audio, thread_ids::host };
        resources.identity = { 751u };
        resources.instance = { 851u };
        resources.owner_wake = wake.endpoint();
        resources.module_state = &module;
        host::CModuleChannel channel{ resources };
        TEST_EXPECT(ctx, channel.initialise(*memory::get_ambient_memory_context(), 32u, 32u));
        modules::CBoundModule binding;
        modules::SBoundModuleTestAccess::install(binding);
        modules::SExecutionV1 child_execution;
        child_execution.create = &CPeerExecution::create;
        child_execution.handle = &CPeerExecution::dispatch;
        child_execution.destroy = &CPeerExecution::destroy;
        if (fault == 0u)
        {
            child_execution.size = offsetof(modules::SExecutionV1, asset_message_contract);
        }
        else if (fault == 3u)
        {
            child_execution.size = offsetof(modules::SExecutionV1, wait);
        }
        else if (fault == 4u)
        {
            child_execution.wait = &SExecutionFixture::wait;
            child_execution.flags = modules::k_execution_native_events;
        }
        else
        {
            child_execution.asset_message_contract = (fault == 1u) ? 0u : 2u;
        }
        const modules::SChildExecution child{ &child_execution, nullptr, thread_ids::audio };
        modules::SExecutionV1 execution;
        execution.initial_child = &child;
        host::CModulePreamble preamble{ resources, channel, binding, execution, *memory::get_ambient_memory_context() };
        TEST_EXPECT(ctx, preamble.activate());
        unsigned creates = 0u, ready = 0u, seals = 0u, closures = 0u;
        for (unsigned turn = 0u; turn < 12u; ++turn)
        {
            preamble.process();
            host::SLifecycleMessage message;
            while (channel.read_host_control(message))
            {
                host::SLifecycleMessage response;
                switch (message.operation)
                {
                    case host::ELifecycle::create_child:
                    {
                        ++creates;
                        break;
                    }
                    case host::ELifecycle::ready:
                    {
                        ++ready;
                        break;
                    }
                    case host::ELifecycle::close_provider_admission:
                    {
                        ++closures;
                        response.operation = host::ELifecycle::provider_admission_closed;
                        TEST_EXPECT(ctx, channel.host_control(response));
                        break;
                    }
                    case host::ELifecycle::seal:
                    {
                        ++seals;
                        response.operation = host::ELifecycle::sealed;
                        TEST_EXPECT(ctx, channel.host_control(response));
                        break;
                    }
                    case host::ELifecycle::stop_module:
                    {
                        break;
                    }
                    default:
                    {
                        TEST_EXPECT(ctx, false);
                        break;
                    }
                }
            }
        }
        TEST_EXPECT(ctx, (preamble.failed() && preamble.destroyed() && (creates == 0u) && (ready == 0u) &&
            (seals == 1u) && (closures == 1u)));
    }
}

//==============================================================================
//  Executive and report fixtures
//==============================================================================

struct SExecutiveFacade
{
    modules::SAudioGenerator generator;
    modules::ESubmission result{ modules::ESubmission::busy };
    unsigned owner_attempts{ 0u }, owners{ 0u }, requests{ 0u }, connects{ 0u }, closes{ 0u }, quiescences{ 0u };
    std::int32_t load_slot{ -1 }, connect_slot{ -1 }, request_slot{ -1 };
    bool valid{ true };
    static modules::ESubmission MV_STD_ABI_CALL owner(void* const cookie, const modules::SDestination& destination,
        threading::CErasedOwnerMsg&& message) noexcept
    {
        SExecutiveFacade& self = *static_cast<SExecutiveFacade*>(cookie);
        ++self.owner_attempts;
        self.valid = self.valid && (destination.kind == modules::SDestination::EKind::host) &&
            (message.owner().payload<modules::EnsureModuleRequest>() != nullptr);
        if (modules::accepted(self.result))
        {
            self.load_slot = message.query_async_slot();
            ++self.owners;
            message = {};
        }
        return self.result;
    }
    static modules::ESubmission MV_STD_ABI_CALL pod(void* const cookie, const modules::SDestination& destination,
        const threading::CErasedPodMsg& message) noexcept
    {
        SExecutiveFacade& self = *static_cast<SExecutiveFacade*>(cookie);
        self.valid = self.valid && (destination.kind == modules::SDestination::EKind::connection) &&
            (((destination.token.value == 77u) && message.is_payload_a<modules::RunTestsRequest>()) ||
                ((destination.token.value == 78u) && message.copy_payload_to(self.generator) &&
                    self.generator.compatible() && self.generator.state && self.generator.fill));
        if (modules::accepted(self.result))
        {
            self.request_slot = message.query_async_slot();
            ++self.requests;
        }
        return self.result;
    }
    static modules::ESubmission MV_STD_ABI_CALL intent(void* const cookie, const modules::SExecutionIntent& intent) noexcept
    {
        SExecutiveFacade& self = *static_cast<SExecutiveFacade*>(cookie);
        switch (intent.kind)
        {
            case modules::SExecutionIntent::EKind::connect:
            {
                ++self.connects;
                self.connect_slot = intent.correlation;
                break;
            }
            case modules::SExecutionIntent::EKind::close_connection:
            {
                ++self.closes;
                break;
            }
            case modules::SExecutionIntent::EKind::connection_quiescent:
            {
                ++self.quiescences;
                break;
            }
            default:
            {
                break;
            }
        }
        return modules::ESubmission::accepted;
    }
    static modules::SConnectionQuery MV_STD_ABI_CALL query(void*, const modules::SDestination& destination) noexcept
    {
        const auto peer = (destination.token.value == 78u) ? module_ids::audio : module_ids::rendering;
        return { destination.token, modules::test_connections::address(peer), 1u, 0u };
    }
};

void executive_dll_retries(tests::TTestContext& ctx, const bool unread)
{
    TInstance<debug_system::CDebugServiceState> debug_service = TInstance<debug_system::CDebugServiceState>::create();
    TEST_EXPECT(ctx, debug_service.is_ready());
    if (!debug_service) return;
    const std::string log = test_environment::test_log_path("ExecutiveRetries");
    const std::string direct = test_environment::test_log_path("ExecutiveRetries_direct");
    TEST_EXPECT(ctx, (debug_service->configure_log_paths(log.c_str(), direct.c_str()) && debug_service->open_logs() &&
        debug_service->start({ thread_ids::debug_service, "executive_retry" })));
    const system_ids::id_type caller_identity = system_context::get_ambient_system_id();
    memory::CMemoryContext* const caller_memory = memory::get_ambient_memory_context();
    SDllAllocation attribution;
    memory::CMemoryAllocator allocator{ &attribution, &SDllAllocation::allocate, &SDllAllocation::free, system_ids::executive };
    memory::CMemoryContext module_memory{ allocator, system_ids::executive };
    modules::CBoundModule binding;
    const modules::SAdvertisedIdentity host_identity{ module_ids::executable,
        { modules::k_binding_abi_major, 0u }, modules::k_binding_abi_major, modules::k_binding_abi_major };
    const std::string filename = test_environment::binary_path(test_environment::module_filename("MorphicExecutive").c_str());
    const platform::path::NativePath path = platform::path::makeNativePath(filename.c_str());
    const bool installed = path.is_ready() && binding.bind(path, module_ids::executive, modules::implementation_identity(module_ids::executive, "executive.main"), host_identity) &&
        binding.install(test_environment::system_registry_view(), module_ids::executive, &module_memory,
            system_context::sequence_counter, debug_service.operator->());
    TEST_EXPECT(ctx, installed);
    if (installed)
    {
        modules::SExecutionV1 coordinator;
        TEST_EXPECT(ctx, (binding.query_execution(coordinator) == modules::EBindingResult::success));
        TEST_EXPECT(ctx, (coordinator.initial_child && coordinator.initial_child->descriptor));
        if (coordinator.initial_child && coordinator.initial_child->descriptor)
        {
            const modules::SExecutionV1 execution = *coordinator.initial_child->descriptor;
            static const modules::SCommunicationV1 functions{ &SExecutiveFacade::pod, &SExecutiveFacade::owner,
                &SExecutiveFacade::intent, &SExecutiveFacade::query };
            for (const bool early_stop : { true, false })
            {
                SExecutiveFacade state;
                modules::CCommunication communication{ functions, &state };
                modules::CHostRestrictionPublication restrictions;
                modules::SHostRestrictionSnapshot snapshot;
                snapshot.generation = 1u;
                snapshot.sampling = 1u;
                TEST_EXPECT(ctx, restrictions.publish(snapshot));
                std::atomic<std::uint32_t> work{ 0u };
                threading::CNotification notification;
                TEST_EXPECT(ctx, notification.initialise(work));
                modules::SHostExecutionContext host_execution;
                host_execution.restriction = restrictions.reader();
                host_execution.notification = notification.reader();
                modules::SExecutionContext context;
                context.address = system_ids::executive;
                context.communication = &communication;
                context.execution = &host_execution;
                void* runtime = nullptr;
                TEST_EXPECT(ctx, binding.prepare_host_call(thread_ids::executive, &context));
                TEST_EXPECT(ctx, (execution.create(&context, &runtime) == modules::EExecutionStatus::success));
                TEST_EXPECT(ctx, runtime);
                if (!runtime) continue;
                modules::SExecutionProgress progress;
                const auto invoke = [&](const modules::EExecutionEvent event, const modules::SExecutionNotification detail = {},
                    const threading::CErasedPodMsg* const message = nullptr, const connections::SSource source = {})
                {
                    modules::SInvocation invocation;
                    invocation.event = event;
                    invocation.notification = detail;
                    invocation.message = message;
                    invocation.source = source;
                    TEST_EXPECT(ctx, binding.prepare_host_call(thread_ids::executive, &context));
                    TEST_EXPECT(ctx, (execution.handle(runtime, &invocation, &progress) == modules::EExecutionStatus::success));
                    TEST_EXPECT(ctx, ((system_context::get_ambient_system_id() == caller_identity) &&
                        (memory::get_ambient_memory_context() == caller_memory)));
                };
                invoke(modules::EExecutionEvent::start);
                TEST_EXPECT(ctx, ((state.owner_attempts == 0u) && !progress.work_pending &&
                    (progress.next_wake_ns == executive::k_timing_retry_ns)));
                if (!early_stop)
                {
                    snapshot.sampling = 0u;
                    TEST_EXPECT(ctx, restrictions.publish(snapshot));
                    invoke(modules::EExecutionEvent::service_async);
                    TEST_EXPECT(ctx, ((state.owner_attempts == 1u) && (state.owners == 0u) && !progress.work_pending));
                    state.result = modules::ESubmission::accepted;
                    invoke(modules::EExecutionEvent::service_async);
                    invoke(modules::EExecutionEvent::service_async);
                    TEST_EXPECT(ctx, ((state.owners == 1u) && (state.owner_attempts == 2u)));
                    snapshot.sampling = 1u;
                    TEST_EXPECT(ctx, restrictions.publish(snapshot));
                    modules::ModuleResult loaded;
                    loaded.module = module_ids::rendering;
                    loaded.status = modules::EModuleStatus::success;
                    loaded.notice = modules::EModuleNotice::acknowledged;
                    threading::CErasedPodMsg message = threading::make_pod_message(state.load_slot, loaded);
                    connections::SSource source;
                    source.kind = connections::SSource::EKind::host;
                    source.address = system_ids::host;
                    invoke(modules::EExecutionEvent::message, {}, &message, source);
                    loaded.notice = modules::EModuleNotice::completed;
                    loaded.available = true;
                    message = threading::make_pod_message(state.load_slot, loaded);
                    invoke(modules::EExecutionEvent::message, {}, &message, source);
                    invoke(modules::EExecutionEvent::service_async);
                    TEST_EXPECT(ctx, ((state.connects == 0u) && !progress.work_pending &&
                        (progress.next_wake_ns == executive::k_timing_retry_ns)));
                    snapshot.sampling = 0u;
                    TEST_EXPECT(ctx, restrictions.publish(snapshot));
                    invoke(modules::EExecutionEvent::service_async);
                    TEST_EXPECT(ctx, (state.connects == 1u));
                    snapshot.sampling = 1u;
                    TEST_EXPECT(ctx, restrictions.publish(snapshot));
                    modules::SExecutionNotification connected;
                    connected.correlation = state.connect_slot;
                    connected.connection = { 77u };
                    connected.connection_status = connections::EStatus::success;
                    invoke(modules::EExecutionEvent::connection_result, connected);
                    invoke(modules::EExecutionEvent::service_async);
                    TEST_EXPECT(ctx, ((state.requests == 0u) && !progress.work_pending));
                    snapshot.sampling = 0u;
                    TEST_EXPECT(ctx, restrictions.publish(snapshot));
                    state.result = modules::ESubmission::published_wake_failed;
                    invoke(modules::EExecutionEvent::service_async);
                    invoke(modules::EExecutionEvent::service_async);
                    TEST_EXPECT(ctx, (state.requests == 1u));
                    snapshot.sampling = 1u;
                    TEST_EXPECT(ctx, restrictions.publish(snapshot));
                    message = threading::make_pod_message(state.request_slot,
                        modules::RunTestsResult{ module_ids::rendering, modules::ETestRunStatus::success, 23u, 0u, 0u });
                    source.kind = connections::SSource::EKind::direct;
                    source.address = modules::test_connections::address(module_ids::rendering);
                    source.connection = connected.connection;
                    invoke(modules::EExecutionEvent::message, {}, &message, source);
                    TEST_EXPECT(ctx, (state.closes == 1u));
                    invoke(modules::EExecutionEvent::connection_closing, connected);
                    invoke(modules::EExecutionEvent::connection_retired, connected);
                    invoke(modules::EExecutionEvent::service_async);
                    TEST_EXPECT(ctx, ((state.quiescences == 1u) && (state.owner_attempts == 2u) &&
                        !progress.work_pending && (progress.next_wake_ns == executive::k_timing_retry_ns)));

                    snapshot.sampling = 0u;
                    TEST_EXPECT(ctx, restrictions.publish(snapshot));
                    state.result = modules::ESubmission::accepted;
                    invoke(modules::EExecutionEvent::service_async);
                    TEST_EXPECT(ctx, (state.owners == 2u));
                    source = {};
                    source.kind = connections::SSource::EKind::host;
                    source.address = system_ids::host;
                    loaded.module = module_ids::audio;
                    loaded.available = false;
                    loaded.notice = modules::EModuleNotice::acknowledged;
                    message = threading::make_pod_message(state.load_slot, loaded);
                    invoke(modules::EExecutionEvent::message, {}, &message, source);
                    loaded.available = true;
                    loaded.notice = modules::EModuleNotice::completed;
                    message = threading::make_pod_message(state.load_slot, loaded);
                    invoke(modules::EExecutionEvent::message, {}, &message, source);
                    invoke(modules::EExecutionEvent::service_async);
                    connected.connection = { 78u };
                    connected.correlation = state.connect_slot;
                    invoke(modules::EExecutionEvent::connection_result, connected);
                    state.result = modules::ESubmission::busy;
                    invoke(modules::EExecutionEvent::service_async);
                    TEST_EXPECT(ctx, (state.requests == 1u));
                    state.result = modules::ESubmission::published_wake_failed;
                    invoke(modules::EExecutionEvent::service_async);
                    invoke(modules::EExecutionEvent::service_async);
                    TEST_EXPECT(ctx, (state.valid && (state.requests == 2u)));
                    if (unread)
                    {
                        modules::SInvocation stale;
                        stale.event = modules::EExecutionEvent::message;
                        stale.source.kind = connections::SSource::EKind::direct;
                        stale.source.address = modules::test_connections::address(module_ids::audio);
                        stale.source.connection = connected.connection;
                        message = threading::make_pod_message((state.request_slot - 1),
                            modules::RunTestsResult{ module_ids::audio, modules::ETestRunStatus::success, 1u });
                        stale.message = &message;
                        TEST_EXPECT(ctx, binding.prepare_host_call(thread_ids::executive, &context));
                        TEST_EXPECT(ctx, (execution.handle(runtime, &stale, &progress) == modules::EExecutionStatus::failed));
                    }
                }
                modules::SExecutionNotification closing;
                closing.connection = { 78u };
                const auto stop = [&]
                {
                    invoke(modules::EExecutionEvent::stop);
                    TEST_EXPECT(ctx, (progress.work_complete && !progress.work_pending && (progress.next_wake_ns == UINT64_MAX)));
                    if (early_stop) return;
                    invoke(modules::EExecutionEvent::connection_closing, closing);
                    //  Stop and local quiescence cannot release peer-visible code or state.
                    TEST_EXPECT(ctx, (execution.destroy(runtime) == modules::EExecutionStatus::failed));
                };
                if (!early_stop && !unread && state.valid && state.generator.fill)
                {
                    exercise_executive_generator(ctx, state.generator, &stop,
                        [](const void* const context) { (*static_cast<decltype(stop)*>(context))(); });
                }
                else stop();
                if (!early_stop)
                {
                    state.generator = {};
                    invoke(modules::EExecutionEvent::connection_retired, closing);
                }
                TEST_EXPECT(ctx, (execution.destroy(runtime) == modules::EExecutionStatus::success));
                TEST_EXPECT(ctx, (state.valid && module_memory.is_attribution_empty()));
            }
        }
        TEST_EXPECT(ctx, binding.unbind());
    }
    TEST_EXPECT(ctx, (attribution.frees == attribution.allocations));
    TEST_EXPECT(ctx, debug_service->stop());
}

struct SReportFixtureFacade
{
    modules::ESubmission admission{ modules::ESubmission::busy };
    unsigned creates{}, stops{};
    static modules::ESubmission MV_STD_ABI_CALL intent(void* const cookie, const modules::SExecutionIntent& request) noexcept
    {
        auto& self = *static_cast<SReportFixtureFacade*>(cookie);
        if (request.kind == modules::SExecutionIntent::EKind::create_child)
        {
            if (!request.child.context || !request.child.descriptor || !request.child.descriptor->is_valid() ||
                (request.child.thread != thread_ids::platform_report))
            {
                return modules::ESubmission::invalid;
            }
            ++self.creates;
            return self.admission;
        }
        if ((request.kind == modules::SExecutionIntent::EKind::stop_child) && (request.endpoint.value == 17u))
        {
            ++self.stops;
            return modules::ESubmission::accepted;
        }
        return modules::ESubmission::invalid;
    }
};

void platform_fixture_report_stop(tests::TTestContext& ctx)
{
#if MV_PLATFORM_WINDOWS
    char previous[512]{};
    std::size_t previous_size{};
    TEST_EXPECT(ctx, (getenv_s(&previous_size, previous, sizeof(previous), "MORPHIC_PUMP_CASE") == 0));
    TEST_EXPECT(ctx, (_putenv_s("MORPHIC_PUMP_CASE", "platform-report-injected") == 0));
    TInstance<debug_system::CDebugServiceState> debug_service = TInstance<debug_system::CDebugServiceState>::create();
    TEST_EXPECT(ctx, debug_service.is_ready());
    if (!debug_service)
    {
        (void)_putenv_s("MORPHIC_PUMP_CASE", previous);
        return;
    }
    const std::string log = test_environment::test_log_path("PlatformFixtureStop");
    const std::string direct = test_environment::test_log_path("PlatformFixtureStop_direct");
    TEST_EXPECT(ctx, (debug_service->configure_log_paths(log.c_str(), direct.c_str()) && debug_service->open_logs() &&
        debug_service->start({ thread_ids::debug_service, "fixture_stop" })));
    SDllAllocation attribution;
    memory::CMemoryAllocator allocator{ &attribution, &SDllAllocation::allocate, &SDllAllocation::free, system_ids::ops::make_system_id(module_ids::platform, thread_ids::host) };
    memory::CMemoryContext module_memory{ allocator, system_ids::ops::make_system_id(module_ids::platform, thread_ids::host) };
    modules::CBoundModule binding;
    const modules::SAdvertisedIdentity host_identity{ module_ids::executable,
        { modules::k_binding_abi_major, 0u }, modules::k_binding_abi_major, modules::k_binding_abi_major };
    const std::string filename = test_environment::binary_path(test_environment::module_filename("MorphicInputPlatform").c_str());
    const platform::path::NativePath path = platform::path::makeNativePath(filename.c_str());
    const bool installed = path.is_ready() && binding.bind(path, module_ids::platform, modules::implementation_identity(module_ids::platform, "platform.input-fixture"), host_identity) &&
        binding.install(test_environment::system_registry_view(), module_ids::platform, &module_memory,
            system_context::sequence_counter, debug_service.operator->());
    TEST_EXPECT(ctx, installed);
    if (installed)
    {
        modules::SExecutionV1 execution;
        TEST_EXPECT(ctx, (binding.query_execution(execution) == modules::EBindingResult::success));
        static const modules::SCommunicationV1 functions{ nullptr, nullptr, &SReportFixtureFacade::intent };
        for (const modules::ESubmission accepted : { modules::ESubmission::busy,
            modules::ESubmission::accepted, modules::ESubmission::published_wake_failed })
        {
            SReportFixtureFacade state;
            modules::CCommunication communication{ functions, &state };
            modules::CHostRestrictionPublication restrictions;
            modules::SHostExecutionContext host_execution;
            host_execution.restriction = restrictions.reader();
            modules::SExecutionContext context;
            context.instance = { 1u };
            context.communication = &communication;
            context.execution = &host_execution;
            void* runtime = nullptr;
            TEST_EXPECT(ctx, binding.prepare_host_call(thread_ids::host, &context));
            TEST_EXPECT(ctx, (execution.create(&context, &runtime) == modules::EExecutionStatus::success));
            if (!runtime) continue;
            modules::SExecutionProgress progress;
            const auto invoke = [&](const modules::EExecutionEvent event, const std::int32_t correlation = 0)
            {
                modules::SInvocation invocation;
                invocation.event = event;
                invocation.time_budget_ns = 2000000u;
                invocation.notification.correlation = correlation;
                invocation.notification.status = services::EServiceStatus::success;
                invocation.notification.first = { 17u };
                TEST_EXPECT(ctx, binding.prepare_host_call(thread_ids::host, &context));
                TEST_EXPECT(ctx, (execution.handle(runtime, &invocation, &progress) == modules::EExecutionStatus::success));
            };
            using Event = modules::EExecutionEvent;
            invoke(Event::start);
            TEST_EXPECT(ctx, ((state.creates == 1u) && !progress.ready));
            state.admission = accepted;
            invoke(Event::service_async);
            TEST_EXPECT(ctx, ((state.creates == 2u) && !progress.ready));
            if (accepted == modules::ESubmission::busy)
            {
                invoke(Event::stop);
            }
            else
            {
                invoke(Event::child_created);
                TEST_EXPECT(ctx, !progress.ready);
                invoke(Event::child_ready);
                TEST_EXPECT(ctx, progress.ready);
                invoke(Event::stop);
                TEST_EXPECT(ctx, ((state.stops == 1u) && !progress.work_complete));
                invoke(Event::child_stop_result, 1);
                invoke(Event::child_ended);
                TEST_EXPECT(ctx, !progress.work_complete);
                invoke(Event::child_retired);
            }
            TEST_EXPECT(ctx, progress.work_complete);
            TEST_EXPECT(ctx, binding.prepare_host_call(thread_ids::host, &context));
            TEST_EXPECT(ctx, (execution.destroy(runtime) == modules::EExecutionStatus::success));
            TEST_EXPECT(ctx, module_memory.is_attribution_empty());
        }
        TEST_EXPECT(ctx, binding.unbind());
    }
    TEST_EXPECT(ctx, (attribution.frees == attribution.allocations));
    TEST_EXPECT(ctx, debug_service->stop());
    TEST_EXPECT(ctx, (_putenv_s("MORPHIC_PUMP_CASE", previous) == 0));
#else
    (void)ctx;
#endif
}

//==============================================================================
//  Native source lifetime across authenticated calls
//==============================================================================

struct SNativeProbe
{
    host::CModulePreamble* preamble{};
    modules::SExecutionProgress result;
    modules::EExecutionStatus status{ modules::EExecutionStatus::success };
    modules::EExecutionEvent failed_event{};
    modules::SNativeWaitFailure failure;
    std::uint64_t now{ 10u };
    unsigned failures{}, messages{}, stops{}, destroys{};
    bool withdrawn{ true }, refuse{}, clock_failed{}, fail_on_return{};

    static platform::threading::WaitError clock(void* const cookie, std::uint64_t& now) noexcept
    {
        const SNativeProbe& self = *static_cast<SNativeProbe*>(cookie);
        now = self.now;
        return self.clock_failed ? platform::threading::WaitError{ platform::threading::EWaitError::native_failure, 4u } :
            platform::threading::WaitError{};
    }
    static modules::EExecutionStatus MV_STD_ABI_CALL create(const modules::SExecutionContext* const context,
        void** const runtime) noexcept
    {
        *runtime = context->creation_context;
        return modules::EExecutionStatus::success;
    }
    static modules::EExecutionStatus MV_STD_ABI_CALL handle(void* const runtime,
        const modules::SInvocation* const invocation, modules::SExecutionProgress* const progress) noexcept
    {
        SNativeProbe& self = *static_cast<SNativeProbe*>(runtime);
        self.withdrawn &= !self.preamble->native_wait().source.generation;
        if (!modules::valid_execution_call(invocation, progress))
        {
            return modules::EExecutionStatus::invalid_argument;
        }
        if (invocation->wait_failure.generation)
        {
            ++self.failures;
            self.failed_event = invocation->event;
            self.failure = invocation->wait_failure;
        }
        if (invocation->event == modules::EExecutionEvent::message) ++self.messages;
        if (invocation->event == modules::EExecutionEvent::stop) ++self.stops;
        *progress = self.result;
        if (self.fail_on_return) self.clock_failed = true;
        if (invocation->event == modules::EExecutionEvent::start) progress->next_wake_ns = 100u;
        return self.status;
    }
    static modules::EExecutionStatus MV_STD_ABI_CALL destroy(void* const runtime) noexcept
    {
        SNativeProbe& self = *static_cast<SNativeProbe*>(runtime);
        self.withdrawn &= !self.preamble->native_wait().source.generation;
        ++self.destroys;
        return self.refuse ? modules::EExecutionStatus::failed : modules::EExecutionStatus::success;
    }
};

enum class ENativeCase
{
    normal, destroy_refusal, unauthorised, failed, malformed, invalid_size, invalid_version,
    clock_failure, deadline_failure, retired_generation, changed_descriptor, failed_generation, retained
};

void native_borrow(tests::TTestContext& ctx, const ENativeCase test)
{
    using namespace platform::threading;
    COwnerWait wake;
    TEST_EXPECT(ctx, (wake.initialise().code == EWaitError::none));
    threading::CEndpointResources resources{ module_ids::executable, module_ids::platform, thread_ids::host };
    resources.identity = { 172u };
    resources.instance = { 52u };
    resources.owner_wake = wake.endpoint();
    host::CModuleChannel channel{ resources };
    TEST_EXPECT(ctx, channel.initialise(*memory::get_ambient_memory_context(), 32u, 32u));
    TEST_EXPECT(ctx, resources.worker_to_host_owned_msgs.initialise(32u));
    modules::CBoundModule binding;
    modules::SBoundModuleTestAccess::install(binding);
    const modules::SExecutionV1 execution{ sizeof(modules::SExecutionV1), 1u,
        ((test == ENativeCase::unauthorised) ? 0u : modules::k_execution_native_events),
        &SNativeProbe::create, &SNativeProbe::handle, &SNativeProbe::destroy };
    SNativeProbe state;
    host::CModulePreamble preamble{ resources, channel, binding, execution, *memory::get_ambient_memory_context(),
        &state, { &state, &SNativeProbe::clock } };
    state.preamble = &preamble;
#if MV_PLATFORM_LINUX
    constexpr SOwnerWaitSource first{ EOwnerWaitSourceKind::readable_descriptor, 0, 1u };
#else
    constexpr SOwnerWaitSource first{ EOwnerWaitSourceKind::owner_queue, -1, 1u };
#endif
    state.result.native_source = first;
    TEST_EXPECT(ctx, preamble.activate());
    preamble.process();
    if (test == ENativeCase::unauthorised)
    {
        TEST_EXPECT(ctx, (preamble.failed() && !preamble.native_wait().source.generation));
        return;
    }
    const host::SNativeWaitBorrow original = preamble.native_wait();
    TEST_EXPECT(ctx, (!preamble.failed() && (original.source.generation == 1u)));
    state.now += 30u;
    state.result.next_wake_ns = 200u;
    TEST_EXPECT(ctx, (channel.to_module.post(threading::make_pod_message(5, services::OpenServiceResult{})) ==
        host::EModulePipePost::published));
    preamble.process();
    TEST_EXPECT(ctx, (state.withdrawn && (state.messages == 1u)));
    std::uint64_t remaining = UINT64_MAX;
    preamble.limit_wait(remaining);
    TEST_EXPECT(ctx, (remaining == 70u)); // An earlier deadline survived message and async renewal.
    state.now += 70u;
    state.result.next_wake_ns = UINT64_MAX;
    TEST_EXPECT(ctx, preamble.work_pending());
    preamble.process();
    TEST_EXPECT(ctx, !preamble.work_pending());

#if MV_PLATFORM_LINUX
    constexpr SOwnerWaitDiagnostic detail{ EOwnerWaitDomain::poll_events, EOwnerWaitOperation::poll_source, 16u };
    host::SNativeWaitBorrow stale = original;
    ++stale.endpoint.value;
    preamble.source_failed(stale, detail);
    stale = original;
    ++stale.instance.value;
    preamble.source_failed(stale, detail);
    stale = original;
    ++stale.source.descriptor;
    preamble.source_failed(stale, detail);
    TEST_EXPECT(ctx, (preamble.native_wait().source.generation == 1u));
    if (test == ENativeCase::failed_generation)
    {
        preamble.source_failed(original, detail);
        preamble.process();
        TEST_EXPECT(ctx, (state.failures == 1u));
        TEST_EXPECT(ctx, (preamble.failed() && !preamble.native_wait().source.generation));
        return;
    }
#endif
    if (test == ENativeCase::retained)
    {
        TEST_EXPECT(ctx, !preamble.activate());
        TEST_EXPECT(ctx, (preamble.retained() && !preamble.native_wait().source.generation));
        return;
    }
    if ((test != ENativeCase::normal) && (test != ENativeCase::destroy_refusal))
    {
        if (test == ENativeCase::failed) state.status = modules::EExecutionStatus::failed;
        if (test == ENativeCase::malformed) state.result.native_source.generation = 0u;
        if (test == ENativeCase::invalid_size) --state.result.size;
        if (test == ENativeCase::invalid_version) ++state.result.version;
        if (test == ENativeCase::clock_failure) state.clock_failed = true;
        if (test == ENativeCase::deadline_failure)
        {
            state.fail_on_return = true;
            state.result.next_wake_ns = 1u;
        }
        if (test == ENativeCase::changed_descriptor) ++state.result.native_source.descriptor;
        if (test == ENativeCase::retired_generation)
        {
            state.result.native_source = {};
            preamble.process();
            TEST_EXPECT(ctx, (!preamble.failed() && !preamble.native_wait().source.generation));
            state.result.native_source = first;
        }
        state.result.stop_requested = 1u;
        preamble.process();
        TEST_EXPECT(ctx, (state.withdrawn && preamble.failed() && !preamble.native_wait().source.generation));
        TEST_EXPECT(ctx, !preamble.application_stop_requested());
        if (test == ENativeCase::failed)
        {
            state.result.stop_requested = 0u;
            state.status = modules::EExecutionStatus::success;
            preamble.process();
            TEST_EXPECT(ctx, (preamble.failed() && preamble.stopping() && state.withdrawn &&
                (state.stops == 1u) && (preamble.native_wait().source.generation == first.generation)));
        }
        return;
    }

    //  Replace on the same number. Only the current execution and generation
    //  can withdraw it, and the next lifecycle callback gets the failure once.
    state.result.native_source.generation = 2u;
    preamble.process();
    TEST_EXPECT(ctx, (preamble.native_wait().source.generation == 2u));
#if MV_PLATFORM_LINUX
    preamble.source_failed(original, detail);
    const host::SNativeWaitBorrow replacement = preamble.native_wait();
    TEST_EXPECT(ctx, (replacement.source.generation == 2u));
    preamble.source_failed(replacement, detail);
    preamble.source_failed(replacement, detail);
    TEST_EXPECT(ctx, (!preamble.native_wait().source.generation && preamble.work_pending()));
    state.result.native_source.generation = 3u;
    host::SLifecycleMessage notice;
    notice.operation = host::ELifecycle::admission_closed;
    TEST_EXPECT(ctx, channel.host_control(notice));
    preamble.process();
    TEST_EXPECT(ctx, ((state.failures == 1u) && (state.failure.generation == 2u) &&
        (state.failed_event == modules::EExecutionEvent::admission_closed)));
    TEST_EXPECT(ctx, ((state.failure.diagnostic.operation == detail.operation) &&
        (state.failure.diagnostic.domain == detail.domain) && (state.failure.diagnostic.native_error == detail.native_error)));
    TEST_EXPECT(ctx, (preamble.native_wait().source.generation == 3u));
    preamble.source_failed(replacement, detail);
    TEST_EXPECT(ctx, (!preamble.work_pending() && (preamble.native_wait().source.generation == 3u)));
#endif
    state.result.next_wake_ns = 1u;
    preamble.request_stop(modules::EExecutionStop::requested);
    preamble.process();
    TEST_EXPECT(ctx, ((state.stops == 1u) && preamble.native_wait().source.generation));
    state.result = {};
    state.result.work_complete = 1u;
    state.refuse = test == ENativeCase::destroy_refusal;
    host::SLifecycleMessage control;
    control.operation = host::ELifecycle::provider_admission_closed;
    TEST_EXPECT(ctx, channel.host_control(control));
    preamble.process();
    TEST_EXPECT(ctx, !preamble.native_wait().source.generation);
    remaining = UINT64_MAX;
    preamble.limit_wait(remaining);
    TEST_EXPECT(ctx, (remaining == 1u)); //  The stop deadline still applies until the seal arrives.
    control = {};
    control.operation = host::ELifecycle::sealed;
    TEST_EXPECT(ctx, channel.host_control(control));
    preamble.process();
    TEST_EXPECT(ctx, (state.withdrawn && (state.destroys == 1u) && !preamble.native_wait().source.generation));
    TEST_EXPECT(ctx, ((preamble.destroyed() != state.refuse) && (preamble.retained() == state.refuse)));
    ++state.now;
    remaining = UINT64_MAX;
    preamble.limit_wait(remaining);
    TEST_EXPECT(ctx, (remaining == UINT64_MAX));
}

void native_borrows(tests::TTestContext& ctx)
{
    modules::SInvocation invocation;
    modules::SExecutionProgress progress;
    TEST_EXPECT(ctx, modules::valid_execution_call(&invocation, &progress));
    --invocation.size;
    TEST_EXPECT(ctx, !modules::valid_execution_call(&invocation, &progress));
    invocation = {};
    ++invocation.version;
    TEST_EXPECT(ctx, !modules::valid_execution_call(&invocation, &progress));
    invocation = {};
    --progress.size;
    TEST_EXPECT(ctx, !modules::valid_execution_call(&invocation, &progress));
    progress = {};
    ++progress.version;
    TEST_EXPECT(ctx, !modules::valid_execution_call(&invocation, &progress));
    for (const ENativeCase test : { ENativeCase::normal, ENativeCase::destroy_refusal, ENativeCase::unauthorised,
        ENativeCase::failed, ENativeCase::malformed, ENativeCase::invalid_size, ENativeCase::invalid_version,
        ENativeCase::clock_failure, ENativeCase::deadline_failure, ENativeCase::retired_generation, ENativeCase::retained })
    {
        native_borrow(ctx, test);
    }
#if MV_PLATFORM_LINUX
    native_borrow(ctx, ENativeCase::changed_descriptor);
    native_borrow(ctx, ENativeCase::failed_generation);
#endif
}

void rejected_execution_roles(tests::TTestContext& ctx)
{
    modules::SExecutionV1 descriptor;
    descriptor.wait = &SExecutionFixture::wait;
    TEST_EXPECT(ctx, !descriptor.is_valid());
    descriptor.create = &SExecutionFixture::create;
    descriptor.handle = &SExecutionFixture::handle;
    descriptor.destroy = &SExecutionFixture::destroy;
    TEST_EXPECT(ctx, descriptor.is_valid());
    modules::CBoundModule pump_binding;
    modules::SBoundModuleTestAccess::install(pump_binding);
    host::SClientRecord pump{ module_ids::executive, 41u, nullptr, { 42u } };
    TEST_EXPECT(ctx, !pump.initialise_execution(pump_binding, descriptor));
    descriptor.flags = modules::k_execution_native_events;
    TEST_EXPECT(ctx, !descriptor.is_valid());
    descriptor.flags = 0u;
    descriptor.size = offsetof(modules::SExecutionV1, wait);
    TEST_EXPECT(ctx, !descriptor.is_valid());
    modules::CBoundModule binding;
    modules::SBoundModuleTestAccess::install(binding);
    for (std::uint32_t mode = 0u; mode < 2u; ++mode)
    {
        threading::CEndpointResources resources{ module_ids::executable, module_ids::audio, thread_ids::audio };
        host::CModuleChannel channel{ resources };
        modules::SExecutionV1 execution;
        if (mode == 1u)
        {
            execution.create = &CPeerExecution::create;
            execution.handle = &CPeerExecution::dispatch;
            execution.destroy = &CPeerExecution::destroy;
            execution.flags = modules::k_execution_native_events;
        }
        host::CModulePreamble preamble{ resources, channel, binding, execution, *memory::get_ambient_memory_context() };
        TEST_EXPECT(ctx, !preamble.activate());
        TEST_EXPECT(ctx, (preamble.failed() && preamble.destroyed() && !preamble.retained() && !preamble.work_pending()));
    }
}

void setup_allocation_rollback(tests::TTestContext& ctx)
{
    modules::CBoundModule binding;
    modules::SBoundModuleTestAccess::install(binding);
    std::size_t rejected = 0u;
    bool reached_success = false;
    for (std::size_t failure = 0u; failure < 24u; ++failure)
    {
        tests::TAllocationFailureFixture allocation;
        memory::CMemoryAllocator allocator{ &allocation, &tests::allocate_with_failure, &tests::deallocate_test_memory };
        memory::CMemoryContext memory{ allocator, system_ids::host };
        {
            tests::TMemoryContextScope scope{ &memory };
            host::SClientRecord client{ module_ids::audio, 98u, nullptr, { 97u } };
            allocation.fail_on = failure;
            const bool ready = client.initialise_execution(binding, {}, nullptr, 32u, 3u);
            if (ready)
            {
                reached_success = true;
                TEST_EXPECT(ctx, (client.channel && client.pending_replies && client.preamble && !allocation.failed));
            }
            else
            {
                ++rejected;
                TEST_EXPECT(ctx, (allocation.failed && !client.channel && !client.pending_replies && !client.preamble));
                TEST_EXPECT(ctx, (memory.get_live_allocation_count() == 0u));
                client.phase = host::EClientPhase::stopped;
                client.incoming_drained = client.terminal_before_drain = true;
                TEST_EXPECT(ctx, (client.execution_quiescent() && client.replies_idle()));
                client.flush();
                TEST_EXPECT(ctx, (client.endpoint->notification_pins == 0u));
            }
        }
        TEST_EXPECT(ctx, memory.is_attribution_empty());
        if (reached_success) break;
    }
    TEST_EXPECT(ctx, (reached_success && (rejected >= 7u))); //  Channel, all four rings, replies and preamble.

}

void serviced_driver(tests::TTestContext& ctx, const EIdleCase mode)
{
    platform::threading::COwnerWait wake;
    TEST_EXPECT(ctx, (wake.initialise().code == platform::threading::EWaitError::none));
    threading::ThreadConfig config;
    config.thread_id = thread_ids::executive;
    config.worker_module_id = module_ids::executive;
    threading::CThreadPackage package{ config, {} };
    TEST_EXPECT(ctx, package.install_owner_wake(wake.endpoint()));
    threading::CThreadResources& resources = package.resources();
    resources.identity = { 582u };
    resources.instance = { 992u };
    host::CModuleChannel channel{ resources };
    TEST_EXPECT(ctx, channel.initialise(*memory::get_ambient_memory_context(), 32u, 32u));
    modules::CBoundModule binding;
    modules::SBoundModuleTestAccess::install(binding);
    modules::SExecutionV1 execution;
    execution.create = &SExecutionFixture::create;
    execution.handle = &SExecutionFixture::handle;
    execution.destroy = &SExecutionFixture::destroy;
    SExecutionFixture state;
    state.mode = mode;
    const bool opted = mode != EIdleCase::ordinary;
    const bool guard = mode == EIdleCase::guard;
    const bool fault = (mode == EIdleCase::failure) || (mode == EIdleCase::malformed) || guard;
    if (opted)
    {
        modules::SBoundModuleTestAccess::install(binding, &SExecutionFixture::provision, &SExecutionFixture::install_memory);
        execution.wait = &SExecutionFixture::wait;
    }
    host::CModulePreamble preamble{ resources, channel, binding, execution, *memory::get_ambient_memory_context(), &state };
    TEST_EXPECT(ctx, package.install_preamble(preamble));
    threading::SBatchShared shared;
    modules::SHostExecutionContext view;
    std::atomic<std::uint32_t> requested{};
    host::CHostRestrictions restrictions;
    if (opted)
    {
        TEST_EXPECT(ctx, (state.device.initialise().code == platform::threading::EWaitError::none));
        if (!guard) TEST_EXPECT(ctx, state.device.endpoint().signal());
        TEST_EXPECT(ctx, package.install_batch_client(shared, module_ids::executive, &binding));
        view.stop = { &requested, wake.endpoint(), &resources.control_state };
        view.subscription.value = 1u;
        view.restriction = restrictions.reader();
        TEST_EXPECT(ctx, package.install_host_execution(view, state.publication));
        resources.signal_consumer();
        TEST_EXPECT(ctx, (resources.wait_predicate.get_word() != 0u));
        if (mode == EIdleCase::rollback)
        {
            //  A previously bound subscription cannot be pinned again.
            TEST_EXPECT(ctx, state.publication.initialise(requested));
            if (package.startup()) std::_Exit(1);
            TEST_EXPECT(ctx, (!resources.notification_pins && !resources.wait_predicate.has_control() &&
                !package.retains_execution() && !package.preparation()));
            TEST_EXPECT(ctx, !package.startup());
            TEST_EXPECT(ctx, package.shutdown());
            return;
        }
    }
    const bool started = package.startup();
    TEST_EXPECT(ctx, started);
    if (!started) return;
    TEST_EXPECT(ctx, !package.startup());
    threading::CWaitDeadline timeout;
    TEST_EXPECT(ctx, (timeout.set_after_milliseconds(5000u).code == platform::threading::EWaitError::none));
    std::uint32_t received = 0u;
    bool stopped = false, closed = false, sealed = false, valid = true;
    bool ready = false, injected = false, expired = false;
    std::uint64_t declined_at{};
    std::uint32_t heartbeat{};
    while (!package.execution_ended())
    {
        host::SLifecycleMessage control;
        while (channel.read_host_control(control))
        {
            if (control.operation == host::ELifecycle::close_provider_admission)
            {
                closed = true;
                valid = valid && (control.frontier.pods == 33u);
                control = {};
                control.operation = host::ELifecycle::provider_admission_closed;
                control.frontier.host_output = 2u;
                valid = valid && channel.host_control(control);
                for (std::int32_t index = 0; index < 2; ++index)
                {
                    valid = valid && (channel.to_module.post(threading::make_pod_message(index, services::OpenServiceResult{})) == host::EModulePipePost::published);
                }
                resources.signal_consumer();
            }
            else if (control.operation == host::ELifecycle::seal)
            {
                sealed = true;
                valid = valid && (control.frontier.pods == 33u);
                control = {};
                control.operation = host::ELifecycle::sealed;
                valid = valid && channel.host_control(control);
            }
            else if (control.operation == host::ELifecycle::ready) ready = true;
            else valid = false;
        }
        threading::CErasedPodMsg message;
        while (channel.read_host_pod(message)) ++received;
        if (ready && (received == 33u)) state.drained.store(true, std::memory_order_release);
        const bool committed = state.phase.load(std::memory_order_acquire) != 0u;
        if (guard && committed && !injected)
        {
            //  The worker has selected its aggregate wait. Neither native
            //  source is ready. Fail only the producer's native leg.
            using namespace platform::threading;
            injected = true;
            TEST_EXPECT(ctx, (wake.begin_cycle().code == EWaitError::none));
            const std::uint32_t before = resources.wait_predicate.get_word();
#if MV_PLATFORM_WINDOWS
            constexpr EOwnerWaitDomain domain = EOwnerWaitDomain::win32;
#else
            constexpr EOwnerWaitDomain domain = EOwnerWaitDomain::errno_value;
#endif
            resources.idle_wake.record_failure({ domain, EOwnerWaitOperation::signal, 91u });
            TEST_EXPECT(ctx, !state.publication.endpoint().signal());
            TEST_EXPECT(ctx, (state.publication.reader().pending() && !state.publication.reader().failed() &&
                (resources.wait_predicate.get_word() != before)));
            CWaitDeadline immediate;
            (void)immediate.set_after_milliseconds(0u);
            TEST_EXPECT(ctx, (wake.wait(immediate).status == EOwnerWaitStatus::activity));
        }
        bool may_stop = !opted || (!fault && committed) || (fault && closed);
        if ((mode == EIdleCase::decline) && may_stop && !stopped)
        {
            std::uint64_t now{};
            (void)platform::threading::query_awake_nanoseconds(now);
            if (!declined_at)
            {
                declined_at = now;
                heartbeat = resources.control_state.query_heartbeat_epoch();
            }
            may_stop = (now - declined_at) >= 320000000u;
            if (may_stop) TEST_EXPECT(ctx, (resources.control_state.query_heartbeat_epoch() == heartbeat));
        }
        if (!stopped && (received == 33u) && state.self_complete.load(std::memory_order_acquire) && may_stop)
        {
            stopped = true;
            package.request_exit();
        }
        std::uint64_t remaining = 0u;
        if ((timeout.remaining_nanoseconds(remaining).code != platform::threading::EWaitError::none) || !remaining)
        {
            if (expired)
            {
                std::cerr << "Serviced fixture could not retire after exit request" << std::endl;
                std::_Exit(1);
            }
            expired = true;
            package.request_exit();
            (void)timeout.set_after_milliseconds(5000u);
        }
        threading::CWaitDeadline next;
        (void)next.set_after_milliseconds(1u);
        (void)wake.begin_cycle();
        (void)wake.wait(next);
    }
    TEST_EXPECT(ctx, (!expired && valid && stopped && closed && sealed && package.execution_ended()));
    if (!package.join_terminated_execution())
    {
        std::cerr << "Serviced fixture could not join" << std::endl;
        std::_Exit(1);
    }
    if (fault)
    {
        const std::uint32_t before = resources.wait_predicate.get_word();
        TEST_EXPECT(ctx, (state.publication.endpoint().signal() && !state.publication.reader().failed() &&
            (resources.wait_predicate.get_word() != before)));
    }
    TEST_EXPECT(ctx, package.retire_host_execution());
    TEST_EXPECT(ctx, package.shutdown());
    TEST_EXPECT(ctx, ((state.self_count == 100u) && (state.host_count == 2u) && (state.admission_count == 1u)));
    TEST_EXPECT(ctx, (state.foreign_rejected && state.valid_sources && (state.destroy_count == 1u)));
    TEST_EXPECT(ctx, ((state.created_on == state.destroyed_on) &&
        (state.created_on != platform::threading::query_current_thread_id())));
    TEST_EXPECT(ctx, (preamble.destroyed() && (preamble.failed() == fault)));
    TEST_EXPECT(ctx, (state.post_stop_service && !requested.load() && (state.inline_runs == (opted ? 1u : 0u))));
    TEST_EXPECT(ctx, (preamble.context().engine_wake.valid() == opted));
    if (guard)
    {
        TEST_EXPECT(ctx, (injected && state.guard_timeouts && ((state.guard_timeouts + 1u) == state.idle_calls) &&
            (resources.idle_wake.diagnostic().native_error == 91u)));
    }
    else if (fault)
    {
        using platform::threading::EOwnerWaitOperation;
        const EOwnerWaitOperation operation = (mode == EIdleCase::failure) ?
            EOwnerWaitOperation::wait : EOwnerWaitOperation::invalid_idle_result;
        TEST_EXPECT(ctx, ((state.idle_calls == 1u) && (resources.idle_wake.diagnostic().operation == operation)));
        if (mode == EIdleCase::failure) TEST_EXPECT(ctx, (resources.idle_wake.diagnostic().native_error == 73u));
    }
    if (mode == EIdleCase::aggregate) TEST_EXPECT(ctx, (state.device_seen && state.due && state.engine_seen && state.discarded));
    if (mode == EIdleCase::decline) TEST_EXPECT(ctx, (state.idle_calls >= 2u));
}

}   //  namespace

static bool read_test_inventory(tests::TTestContext& ctx, host::CModuleInventory& inventory, filesystem_image::CImage& image)
{
    CLiveDocument document;
    const bool loaded = (filesystem_image::scan_manifest("development/root-manifest.json", document) ==
        filesystem_image::EScanStatus::success) && image.adopt(std::move(document)) &&
        !inventory.read("development/bootstrap/modules.json", image);
    TEST_EXPECT(ctx, loaded);
    return loaded;
}

void run_dependency_delivery_tests(tests::TTestContext& ctx)
{
    filesystem_image::CImage image;
    host::CModuleInventory inventory;
    if (!read_test_inventory(ctx, inventory, image))
    {
        return;
    }
    observation_rearming(ctx, inventory);
    dependency_delivery(ctx, inventory, EFailureTiming::before_issue, 1u);
    dependency_delivery(ctx, inventory, EFailureTiming::before_issue, 2u);
    dependency_delivery(ctx, inventory, EFailureTiming::after_issue, 1u);
    dependency_delivery(ctx, inventory, EFailureTiming::terminal_before_issue, 2u);
    dependency_delivery(ctx, inventory, EFailureTiming::terminal_before_dispatch, 1u);
}

void run_module_preamble_tests(tests::TTestContext& ctx)
{
    run_dependency_delivery_tests(ctx);
    preparation_capacity(ctx, false);
    preparation_capacity(ctx, true);
    filesystem_image::CImage image;
    host::CModuleInventory inventory;
    if (read_test_inventory(ctx, inventory, image)) lost_binding_job(ctx, inventory, image);
    run_lifecycle_fixture_tests(ctx);
    execution_boundary(ctx);
    rejected_child_contracts(ctx);
    provider_facade_requests(ctx);
    provider_pending_lifetimes(ctx);
    pressure_diagnostics(ctx);
    executive_timing_policy(ctx);
    pressure_and_fairness(ctx);
    bounded_storage(ctx);
    retained_reply_storage(ctx);
    finite_output_turns(ctx);
    common_dispatch_and_frontiers(ctx);
    notification_budget_keeps_batch_runnable(ctx, 63u, "63 lifecycle replies");
    notification_budget_keeps_batch_runnable(ctx, 64u, "64 lifecycle replies");
    notification_budget_keeps_batch_runnable(ctx, 65u, "65 lifecycle replies");
    standard_coordinator_controls(ctx);
    run_pump_fixture_tests(ctx);
    run_input_fixture_tests(ctx);
    executive_dll_retries(ctx, false);
    executive_dll_retries(ctx, true);
    rejected_execution_roles(ctx);
    native_borrows(ctx);
    setup_allocation_rollback(ctx);
    serviced_driver(ctx, EIdleCase::ordinary);
#if MV_PLATFORM_WINDOWS || MV_PLATFORM_LINUX
    serviced_driver(ctx, EIdleCase::aggregate);
    serviced_driver(ctx, EIdleCase::decline);
    serviced_driver(ctx, EIdleCase::failure);
    serviced_driver(ctx, EIdleCase::malformed);
    serviced_driver(ctx, EIdleCase::guard);
    serviced_driver(ctx, EIdleCase::rollback);
#endif
}

int run_host_control_pressure_focused()
{
    tests::TTestContext ctx;
    preparation_capacity(ctx, false);
    preparation_capacity(ctx, true);
    pressure_and_fairness(ctx);
    retained_reply_storage(ctx);
    finite_output_turns(ctx);
    return ctx.report("Host module control pressure");
}

int run_host_binding_failure_focused()
{
    tests::TTestContext ctx;
    filesystem_image::CImage image;
    host::CModuleInventory inventory;
    if (read_test_inventory(ctx, inventory, image)) lost_binding_job(ctx, inventory, image);
    return ctx.report("Host binding worker failure");
}

int run_host_observation_focused()
{
    tests::TTestContext ctx;
    run_dependency_delivery_tests(ctx);
    return ctx.report("Host module observation and dependency delivery");
}

//  Report elapsed cost without a scheduler-dependent pass threshold. One
//  publisher, no sleeping consumer. Include reset/drain in each burst.
static void measure_worker_wakes(tests::TTestContext& ctx)
{
    using namespace platform::threading;
    threading::CThreadResources resources{ module_ids::executable, module_ids::executive, thread_ids::executive, {} };
    TEST_EXPECT(ctx, resources.wait_predicate.acquire_control());
    TEST_EXPECT(ctx, (resources.idle_wake.initialise().code == EWaitError::none));
    resources.wait_target = &resources.wait_predicate;
    constexpr unsigned count = 65536u;
    for (const unsigned burst : { 1u, 64u })
    {
        for (const bool native : { false, true })
        {
            resources.native_wait = native ? &resources.idle_wake : nullptr;
            std::uint64_t start{}, end{};
            bool valid = query_awake_nanoseconds(start).code == EWaitError::none;
            for (unsigned i = 0u; i < count; i += burst)
            {
                if (native && (resources.idle_wake.begin_cycle().code != EWaitError::none)) valid = false;
                for (unsigned j = 0u; j < burst; ++j) resources.wake_worker();
            }
            TEST_EXPECT(ctx, (valid && (query_awake_nanoseconds(end).code == EWaitError::none) && (end >= start)));
            std::cout << "Worker wake, native=" << native << ", burst=" << burst << ", ns/publication="
                << (static_cast<double>(end - start) / count) << '\n';
        }
    }
    TEST_EXPECT(ctx, (resources.wait_predicate.get_word() == (count << 2u)));
    resources.wait_predicate.release_control();
}

int run_module_preamble_focused()
{
    tests::TTestContext ctx;
    run_module_preamble_tests(ctx);
    measure_worker_wakes(ctx);
    return ctx.report("ModulePreamble");
}

void run_provider_facade_tests(tests::TTestContext& ctx)
{
    provider_facade_requests(ctx);
    provider_pending_lifetimes(ctx);
}

void run_standard_coordinator_tests(tests::TTestContext& ctx)
{
    standard_coordinator_controls(ctx);
}

int run_platform_execution_focused()
{
#if MV_PLATFORM_WINDOWS
    tests::TTestContext ctx;
    platform_fixture_report_stop(ctx);
    return ctx.report("PlatformExecution");
#else
    std::cerr << "Platform execution fixture checks require Windows.\n";
    return 1;
#endif
}

int run_lifecycle_executive_focused()
{
    tests::TTestContext ctx;
    run_lifecycle_executive_fixture_tests(ctx);
    return ctx.report("LifecycleExecutive");
}

int run_lifecycle_service_focused()
{
    tests::TTestContext ctx;
    run_lifecycle_service_fixture_tests(ctx);
    return ctx.report("LifecycleService");
}

void run_executive_submission_failure(tests::TTestContext& ctx, modules::CBoundModule& binding)
{
    modules::SExecutionV1 coordinator;
    TEST_EXPECT(ctx, (binding.query_execution(coordinator) == modules::EBindingResult::success));
    if (!coordinator.initial_child || !coordinator.initial_child->descriptor)
    {
        TEST_EXPECT(ctx, false);
        return;
    }
    const modules::SExecutionV1 execution = *coordinator.initial_child->descriptor;
    static const modules::SCommunicationV1 functions{ &SExecutiveFacade::pod, &SExecutiveFacade::owner,
        &SExecutiveFacade::intent, &SExecutiveFacade::query };
    SExecutiveFacade state;
    state.result = modules::ESubmission::invalid;
    modules::CCommunication communication{ functions, &state };
    modules::CHostRestrictionPublication publication;
    modules::SHostRestrictionSnapshot snapshot;
    snapshot.generation = 1u;
    TEST_EXPECT(ctx, publication.publish(snapshot));
    threading::CNotification notification;
    std::atomic<std::uint32_t> pending{ 0u };
    TEST_EXPECT(ctx, notification.initialise(pending));
    modules::SHostExecutionContext view;
    view.restriction = publication.reader();
    view.notification = notification.reader();
    modules::SExecutionContext context;
    context.address = system_ids::executive;
    context.communication = &communication;
    context.execution = &view;
    void* runtime = nullptr;
    TEST_EXPECT(ctx, binding.prepare_host_call(thread_ids::executive, &context));
    TEST_EXPECT(ctx, (execution.create(&context, &runtime) == modules::EExecutionStatus::success));
    if (!runtime) return;
    modules::SInvocation invocation;
    invocation.event = modules::EExecutionEvent::start;
    modules::SExecutionProgress progress;
    TEST_EXPECT(ctx, binding.prepare_host_call(thread_ids::executive, &context));
    TEST_EXPECT(ctx, (execution.handle(runtime, &invocation, &progress) == modules::EExecutionStatus::failed));
    TEST_EXPECT(ctx, (state.valid && (state.owner_attempts == 1u) && !state.owners));
    invocation.event = modules::EExecutionEvent::stop;
    TEST_EXPECT(ctx, binding.prepare_host_call(thread_ids::executive, &context));
    TEST_EXPECT(ctx, (execution.handle(runtime, &invocation, &progress) == modules::EExecutionStatus::success));
    TEST_EXPECT(ctx, (progress.work_complete && !progress.work_pending));
    TEST_EXPECT(ctx, binding.prepare_host_call(thread_ids::executive, &context));
    TEST_EXPECT(ctx, (execution.destroy(runtime) == modules::EExecutionStatus::success));
}
