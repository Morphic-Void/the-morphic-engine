
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    ConnectionRetention_test_cases.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    30 Nov 26
//
//  Host component retention through admission closure, quiescence and native exit.

#include "tests/test_suites/ConnectionRetention_test_cases.hpp"
#include "tests/support/test_context.hpp"
#include "tests/support/test_scopes.hpp"
#include "tests/support/test_allocator.hpp"
#include "tests/support/thread_helpers.hpp"
#include "host/runtime/execution/direct_connections.hpp"
#include "host/runtime/host_restrictions.hpp"
#include "framework/threading/CThreadContext.hpp"
#include "framework/threading/messages/message_errors.hpp"
#include <atomic>
#include <chrono>
#include <cstring>
#include <thread>
#include "tests/environment/local_type_ids.hpp"
#include "tests/vulkan_audit/terminal_grant.hpp"

namespace
{
using tests::TTestContext;
using Clock = std::chrono::steady_clock;

template<typename F>
bool await(F&& condition)
{
    const Clock::time_point end = Clock::now() + std::chrono::seconds(5);
    while (!condition())
    {
        if (Clock::now() >= end) return false;
        std::this_thread::yield();
    }
    return true;
}

//  A broken lifetime guard must not make the fixture dereference freed storage
//  or unwind stack state still borrowed by a native worker.
void require(TTestContext& ctx, const bool condition, const char* const description)
{
    ctx.expect(condition, description, __LINE__, __FILE__);
    if (!condition)
    {
        std::cerr << "ConnectionRetention unsafe teardown avoided: " << description << std::endl;
        std::_Exit(1);
    }
}

//==============================================================================
//  Worker exit gates and allocation tracking
//==============================================================================

struct SExitGate
{
    std::atomic<bool> controller_ready{ false }, entered{ false }, joining{ false };
    std::atomic<bool> returned{ false }, release{ false }, completed{ false };
};

struct SExitTail
{
    SExitGate* gate{ nullptr };
    ~SExitTail()
    {
        if (!gate) return;
        gate->entered.store(true, std::memory_order_release);
        while (!gate->release.load(std::memory_order_acquire)) std::this_thread::yield();
        gate->completed.store(true, std::memory_order_release);
    }
};

struct SAllocationLedger
{
    struct SBlock { void* pointer{ nullptr }; bool released{ false }; };
    SBlock backing[16];
    unsigned count{ 0u }, allocated{ 0u }, freed{ 0u };
    bool capture{ false }, premature_free{ false };
    const SExitGate* gate{ nullptr };

    //  Only the owner allocates/frees engine storage in this fixture. Native
    //  workers use already-installed endpoints and test-owned atomic state.
    static void* MV_STD_ABI_CALL allocate(void* const cookie, const std::size_t alignment,
        const std::size_t bytes) noexcept
    {
        SAllocationLedger& self = *static_cast<SAllocationLedger*>(cookie);
        void* const result = tests::allocate_scalar_test_memory(nullptr, alignment, bytes);
        if (result)
        {
            ++self.allocated;
            if (self.capture)
            {
                if (self.count == 16u) std::_Exit(2);
                self.backing[self.count++] = { result, false };
            }
        }
        return result;
    }
    static bool MV_STD_ABI_CALL free(void* const cookie, const std::size_t alignment,
        void* const pointer) noexcept
    {
        SAllocationLedger& self = *static_cast<SAllocationLedger*>(cookie);
        if (pointer)
        {
            ++self.freed;
            for (unsigned index = 0u; index < self.count; ++index)
            {
                SBlock& block = self.backing[index];
                if ((block.pointer == pointer) && !block.released)
                {
                    block.released = true;
                    if (self.gate && !self.gate->completed.load(std::memory_order_acquire))
                    {
                        self.premature_free = true;
                    }
                }
            }
        }
        return tests::deallocate_scalar_test_memory(nullptr, alignment, pointer);
    }
    bool all_live() const noexcept
    {
        for (unsigned index = 0u; index < count; ++index)
        {
            if (backing[index].released) return false;
        }
        return count != 0u;
    }
    bool all_released() const noexcept
    {
        for (unsigned index = 0u; index < count; ++index)
        {
            if (!backing[index].released) return false;
        }
        return count != 0u;
    }
};

bool publish(const host::SDirectEndpointDescriptor& descriptor, const bool bulk) noexcept
{
    if (bulk)
    {
        const memory::CMemoryView view = descriptor.bulk_producer->producer_data();
        if (!view || (view.bytes() != 129u)) return false;
        std::memset(view.data(), 0x5a, view.bytes());
        (void)descriptor.bulk_producer->publish();
        return true;
    }
    threading::CErasedPodMsg message;
    message.assign_payload(threading::UnrecognisedMsg{ system_type_ids::unrecognised_msg });
    return descriptor.outgoing->post(message) == host::EModulePipePost::published;
}

//==============================================================================
//  Connection retention during worker exit
//==============================================================================

struct SWorker
{
    bool bulk{ false }, use_tail{ false };
    const host::SDirectEndpointDescriptor* descriptor{ nullptr };
    std::atomic<bool> entered{ false }, finish{ false }, mark_terminal{ false }, terminal{ false };
    std::atomic<bool> signal{ false }, signalled{ false };
    std::atomic<bool> operate{ false }, admitted{ false }, operation_finish{ false }, operation_done{ false };
    std::atomic<bool> published{ false }, operation_signalled{ false };
    SExitGate tail;
    vulkan_tests::CTerminalGrant* grant{};

    static bool MV_STD_ABI_CALL prepare(void* const cookie, const thread_ids::id_type thread_id,
        void* const resources) noexcept
    {
        return tests::TThreadFixtureState<SWorker>::prepare(cookie, thread_id, resources);
    }
    static std::uint32_t MV_STD_ABI_CALL run(void* const data) noexcept
    {
        SWorker& self = tests::TThreadFixtureState<SWorker>::get();
        if (self.use_tail)
        {
            static thread_local SExitTail tail;
            tail.gate = &self.tail;
        }
        threading::CThreadContext context{ *static_cast<threading::CThreadResources*>(data) };
        self.entered.store(true, std::memory_order_release);
        const bool finished = await([&] {
            if (self.grant && self.grant->requested.load(std::memory_order_acquire))
            {
                if (!self.grant->borrow(*self.descriptor, self.finish)) std::_Exit(2);
                return true;
            }
            if (self.mark_terminal.load(std::memory_order_acquire) && !self.terminal.load())
            {
                context.mark_exited();
                self.terminal.store(true, std::memory_order_release);
            }
            if (self.signal.load(std::memory_order_acquire) && !self.signalled.load())
            {
                self.signalled.store(self.descriptor->peer_notification.signal(), std::memory_order_release);
            }
            if (self.operate.load(std::memory_order_acquire) && !self.operation_done.load())
            {
                {
                    const host::CDirectOperation operation{ self.descriptor->admission };
                    if (!operation) std::_Exit(2);
                    self.admitted.store(true, std::memory_order_release);
                    if (!await([&] { return self.operation_finish.load(std::memory_order_acquire); }))
                    {
                        std::_Exit(2);
                    }
                    self.published.store(publish(*self.descriptor, self.bulk), std::memory_order_relaxed);
                    self.operation_signalled.store(self.descriptor->peer_notification.signal(), std::memory_order_relaxed);
                }
                self.operation_done.store(true, std::memory_order_release);
            }
            return self.finish.load(std::memory_order_acquire);
        });
        if (!finished) std::_Exit(2);
        return 0u;
    }
};

void initialise_endpoint(TTestContext& ctx, host::SClientRecord& client,
    const platform::threading::SWakeEndpoint wake, memory::CMemoryContext& memory)
{
    //  Component drivers own both channel roles sequentially. The raw native
    //  worker never consumes this lifecycle lane; no module preamble is active.
    client.owner_wake = wake;
    client.endpoint->owner_wake = wake;
    client.endpoint->control_state.install_owner_wake(wake);
    client.endpoint->instance = client.instance;
    client.endpoint->identity = client.identity;
    require(ctx, client.channel.emplace(*client.endpoint), "construct endpoint lifecycle channel");
    require(ctx, client.channel->initialise(memory), "initialise endpoint lifecycle channel");
}

host::SLifecycleMessage receive(TTestContext& ctx, host::SClientRecord& client,
    const host::ELifecycle operation)
{
    host::SLifecycleMessage message;
    require(ctx, client.channel->read_preamble_control(message), "receive lifecycle message");
    require(ctx, (message.operation == operation), "expected lifecycle operation");
    return message;
}

void retained(TTestContext& ctx, const host::CDirectConnections& connections,
    const host::SClientRecord& first, const host::SClientRecord& second, const SAllocationLedger& ledger)
{
    require(ctx, (!connections.empty() && ledger.all_live()), "connection backing retained before quiescence");
    require(ctx, ((first.endpoint->notification_pins == 1u) && (second.endpoint->notification_pins == 1u)),
        "both connection notification pins retained");
    TEST_EXPECT(ctx, (!connections.client_idle(first) && !connections.client_idle(second)));
}

memory::CMemoryConstView acquire_payload(TTestContext& ctx, const host::SDirectEndpointDescriptor& receiver,
    const bool bulk)
{
    if (bulk)
    {
        require(ctx, receiver.bulk_consumer->discard_and_acquire(), "acquire published bulk buffer");
        const memory::CMemoryConstView view = receiver.bulk_consumer->consumer_data();
        require(ctx, (view && (view.bytes() == 129u)), "consumer view has requested capacity");
        return view;
    }
    threading::CErasedPodMsg message;
    require(ctx, receiver.incoming->read(message), "retained POD payload remains readable");
    threading::UnrecognisedMsg payload{};
    require(ctx, message.copy_payload_to(payload), "retained POD payload has expected type");
    TEST_EXPECT(ctx, (payload.msg_id == system_type_ids::unrecognised_msg));
    TEST_EXPECT(ctx, !receiver.incoming->read(message));
    return {};
}

void check_view(TTestContext& ctx, const memory::CMemoryConstView view)
{
    if (!view) return;
    const unsigned char* const bytes = static_cast<const unsigned char*>(view.data());
    bool intact = true;
    for (std::size_t index = 0u; index < view.bytes(); ++index)
    {
        intact = intact && (bytes[index] == 0x5au);
    }
    TEST_EXPECT(ctx, intact);
}

enum class ECase { explicit_quiescence, admitted_operation, terminal, native_exit };

void run_case(TTestContext& ctx, memory::CMemoryContext& memory, SAllocationLedger& ledger,
    const ECase scenario, const bool bulk, const bool receiver_first = false,
    const bool defer_peer_quiescence = false, const bool structural = false,
    vulkan_tests::CTerminalGrant* const grant = nullptr)
{
    platform::system::CPerfCountConversion conversion;
    require(ctx, conversion.init(), "initialise worker clock");
    platform::threading::COwnerWait owner;
    require(ctx, (owner.initialise().code == platform::threading::EWaitError::none), "initialise owner wake");
    SWorker state;
    state.grant = grant;
    state.bulk = bulk;
    state.use_tail = scenario == ECase::native_exit;
    const threading::ThreadConfig config{ thread_ids::executive, module_ids::executive,
        platform::threading::EThreadPriority::Normal, &SWorker::run, &SWorker::prepare, &state };
    threading::CThreadPackage package{ config, conversion };
    host::SClientRecord first{ module_ids::executive, 901u, &package, { 1901u } };
    host::SClientRecord second{ (structural ? first.module : module_ids::rendering), 902u, nullptr,
        { (structural ? first.instance.value : 1902u) } };
    initialise_endpoint(ctx, first, owner.endpoint(), memory);
    initialise_endpoint(ctx, second, owner.endpoint(), memory);
    host::CHostRestrictions restrictions;
    host::CDirectConnections connections;
    std::thread controller;
    if (state.use_tail)
    {
        controller = std::thread([&] {
            state.tail.controller_ready.store(true, std::memory_order_release);
            if (!await([&] { return state.tail.joining.load(std::memory_order_acquire); }))
            {
                std::_Exit(2);
            }
            const Clock::time_point end = Clock::now() + std::chrono::milliseconds(250);
            while (!state.tail.returned.load(std::memory_order_acquire) && (Clock::now() < end))
            {
                std::this_thread::yield();
            }
            state.tail.release.store(true, std::memory_order_release);
        });
        require(ctx, await([&] { return state.tail.controller_ready.load(std::memory_order_acquire); }),
            "controller enters before native worker startup");
    }
    require(ctx, package.startup(), "start native connection participant");
    require(ctx, await([&] { return state.entered.load(std::memory_order_acquire); }), "worker enters callback");
    connections.register_client(first, 0);
    connections.register_client(second, 0);
    first.flush_controls();
    second.flush_controls();
    TEST_EXPECT(ctx, (receive(ctx, first, host::ELifecycle::participated).notification.connection_status == connections::EStatus::success));
    TEST_EXPECT(ctx, (receive(ctx, second, host::ELifecycle::participated).notification.connection_status == connections::EStatus::success));
    host::SDirectRequest request;
    if (structural) request.pod_admission = connections::EPodAdmission::same_module_structural;
    request.first = system_ids::ops::make_system_id(first.module, first.endpoint->thread_id);
    request.second = system_ids::ops::make_system_id(second.module, second.endpoint->thread_id);
    if (bulk)
    {
        request.bulk_peer = second.module;
        request.bulk = { 129u, first.module };
    }
    connections.request(first, &first, &second, request, 7, restrictions.reader());
    connections.progress();
    const connections::SToken token = receive(ctx, first, host::ELifecycle::offer).notification.connection;
    TEST_EXPECT(ctx, (receive(ctx, second, host::ELifecycle::offer).notification.connection.value == token.value));
    connections.decision(first, token, connections::EStatus::success);
    //  Capture allocations made by installation, not the retained coordinator
    //  collection capacity or endpoint channel storage.
    ledger.capture = true;
    connections.decision(second, token, connections::EStatus::success);
    ledger.capture = false;
    connections.progress();
    const host::SDirectEndpointDescriptor* const sender = receive(ctx, first, host::ELifecycle::install).descriptor;
    const host::SDirectEndpointDescriptor* const receiver = receive(ctx, second, host::ELifecycle::install).descriptor;
    require(ctx, (sender && receiver), "installation exposes both descriptors");
    retained(ctx, connections, first, second, ledger);
    TEST_EXPECT(ctx, ((sender->token.value == token.value) && (receiver->token.value == token.value)));
    require(ctx, (bulk ? (sender->bulk_producer && receiver->bulk_consumer) :
        (sender->outgoing && (sender->outgoing == receiver->incoming))), "matching transport endpoints");
    connections.ready(first, token);
    connections.ready(second, token);
    connections.progress();
    (void)receive(ctx, first, host::ELifecycle::activate);
    (void)receive(ctx, second, host::ELifecycle::activate);
    connections.activated(first, token);
    connections.activated(second, token);
    connections.progress();
    const host::SLifecycleMessage result = receive(ctx, first, host::ELifecycle::connection_result);
    TEST_EXPECT(ctx, ((result.correlation == 7) && (result.notification.connection_status == connections::EStatus::success)));
    require(ctx, sender->admission->available(), "activated admission is open");
    state.descriptor = sender;
    memory::CMemoryConstView held;
    if (scenario == ECase::admitted_operation)
    {
        state.operate.store(true, std::memory_order_release);
        require(ctx, await([&] { return state.admitted.load(std::memory_order_acquire); }), "native operation holds admission");
    }
    else
    {
        const host::CDirectOperation operation{ sender->admission };
        require(ctx, static_cast<bool>(operation), "admit initial payload publication");
        require(ctx, publish(*sender, bulk), "publish retained payload");
        require(ctx, sender->peer_notification.signal(), "notify initial publication");
        if (bulk) held = acquire_payload(ctx, *receiver, true);
    }
    if (grant)
    {
        require(ctx, grant->publish(*receiver), "Rendering publishes retained grant on the structural Host route");
        grant->requested.store(true, std::memory_order_release);
        require(ctx, await([&] { return grant->borrowed.load(std::memory_order_acquire); }), "native peer holds grant");
        std::cout << "native peer " << first.identity.value << " holds generation 1 grant 1 on token " << token.value << '\n';
    }
    else if ((scenario == ECase::terminal) || (scenario == ECase::native_exit))
    {
        state.mark_terminal.store(true, std::memory_order_release);
        require(ctx, await([&] { return state.terminal.load(std::memory_order_acquire); }), "publish terminal control state");
        TEST_EXPECT(ctx, (package.query_state() == threading::EThreadRunState::Exited));
        TEST_EXPECT(ctx, (!package.execution_ended() && !first.terminal()));
    }
    connections.close(first, token, connections::EStatus::cancelled);
    connections.progress();
    retained(ctx, connections, first, second, ledger);
    (void)receive(ctx, first, host::ELifecycle::closing);
    (void)receive(ctx, second, host::ELifecycle::closing);
    if (grant)
    {
        require(ctx, grant->close(), "owner acknowledges local use while retaining exposed backing");
        std::cout << "owner " << second.identity.value << " closed token " << token.value << " with grant still live\n";
    }
    TEST_EXPECT(ctx, !sender->admission->available());
    {
        const host::CDirectOperation refused{ sender->admission };
        TEST_EXPECT(ctx, !refused);
    }
    TEST_EXPECT(ctx, !package.shutdown());
    if (scenario == ECase::admitted_operation)
    {
        TEST_EXPECT(ctx, !sender->admission->drained());
        //  Deliberately supply coordinator acknowledgements while the test-owned
        //  operation is held, isolating its admission-drain guard. This is not
        //  a claim about a real module preamble's acknowledgement generation.
        connections.quiescent(first, token);
        connections.quiescent(second, token);
        connections.progress();
        retained(ctx, connections, first, second, ledger);
        state.operation_finish.store(true, std::memory_order_release);
        require(ctx, await([&] { return state.operation_done.load(std::memory_order_acquire); }), "admitted operation completes");
        retained(ctx, connections, first, second, ledger);
        TEST_EXPECT(ctx, (state.published.load() && state.operation_signalled.load()));
        held = acquire_payload(ctx, *receiver, bulk);
        check_view(ctx, held);
        held = memory::CMemoryConstView{};
        require(ctx, sender->admission->drained(), "completed operation releases admission");
        connections.progress();
    }
    else if (scenario == ECase::explicit_quiescence)
    {
        require(ctx, sender->admission->drained(), "closed admission is drained");
        if (receiver_first)
        {
            if (!bulk) (void)acquire_payload(ctx, *receiver, false);
            check_view(ctx, held);
            held = memory::CMemoryConstView{};
        }
        connections.quiescent((receiver_first ? second : first), token);
        connections.progress();
        retained(ctx, connections, first, second, ledger);
        if (!receiver_first)
        {
            if (!bulk) (void)acquire_payload(ctx, *receiver, false);
            check_view(ctx, held);
            held = memory::CMemoryConstView{}; // Relinquish before acknowledging its side.
        }
        connections.quiescent((receiver_first ? first : second), token);
        connections.progress();
    }
    else
    {
        if (!bulk) (void)acquire_payload(ctx, *receiver, false);
        check_view(ctx, held);
        held = memory::CMemoryConstView{};
        receiver->notification.clear_pending();
        if (!defer_peer_quiescence) connections.quiescent(second, token);
        connections.progress();
        retained(ctx, connections, first, second, ledger);
        TEST_EXPECT(ctx, !package.join_terminated_execution());
        if (!grant)
        {
            state.signal.store(true, std::memory_order_release);
            require(ctx, await([&] { return state.signalled.load(std::memory_order_acquire); }), "late native notification succeeds");
        }
        state.finish.store(true, std::memory_order_release);
        require(ctx, await([&] { return package.execution_ended(); }), "native entry returns");
        //  No native worker consumes lifecycle channels or submits Host ingress.
        //  Establish the drain proof from actual return and empty ingress.
        threading::CErasedPodMsg unused;
        require(ctx, !first.read(unused), "terminal participant has no undrained Host POD ingress");
        first.terminal_before_drain = first.incoming_drained = true;
        require(ctx, first.execution_quiescent(), "terminal fallback is eligible");
        if (state.use_tail)
        {
            require(ctx, await([&] { return state.tail.entered.load(std::memory_order_acquire); }), "worker enters native exit gate");
            retained(ctx, connections, first, second, ledger);
            require(ctx, sender->admission->drained(), "no admission guard masks missing join");
            ledger.gate = &state.tail;
            state.tail.joining.store(true, std::memory_order_release);
            connections.progress(); // This operation must perform the native join itself.
            const bool exit_completed_at_return = state.tail.completed.load(std::memory_order_acquire);
            state.tail.returned.store(true, std::memory_order_release);
            require(ctx, exit_completed_at_return, "native exit completed before connection progression returned");
            if (grant) std::cout << "Host completed native join while owner retained grant\n";
            controller.join();
            TEST_EXPECT(ctx, !ledger.premature_free);
            ledger.gate = nullptr;
        }
        else connections.progress();
        if (defer_peer_quiescence)
        {
            //  Joining the native side does not release either pin while the
            //  peer still withholds quiescence. Inspect on the owner thread;
            //  reading its non-atomic pin counters from TLS cleanup would race.
            retained(ctx, connections, first, second, ledger);
            connections.quiescent(second, token);
            connections.progress();
        }
    }
    require(ctx, (connections.empty() && ledger.all_released()), "retirement releases captured connection backing");
    TEST_EXPECT(ctx, ((first.endpoint->notification_pins == 0u) && (second.endpoint->notification_pins == 0u)));
    TEST_EXPECT(ctx, (connections.client_idle(first) && connections.client_idle(second) && !connections.failed()));
    if ((scenario == ECase::explicit_quiescence) || (scenario == ECase::admitted_operation))
    {
        TEST_EXPECT(ctx, !package.execution_ended());
        (void)receive(ctx, first, host::ELifecycle::retired);
    }
    const host::SLifecycleMessage retired = receive(ctx, second, host::ELifecycle::retired);
    if (grant)
    {
        if (grant->children_unproved())
        {
            require(ctx, grant->retained_after_join(retired.notification.connection),
                "actual Host join does not prove native children clean; owner retirement fails and retains parent/backing");
            if (grant->compute_unproved())
            {
                std::cout << "Expected native-clean failure: actual Host join completed; controlled compute fence, device, instance and backing remain retained\n";
            }
            else if (grant->session_unproved())
            {
                std::cout << "Expected native-clean failure: actual Host join completed; controlled session native ledger retains device, instance and backing independently of pipeline child scope\n";
            }
            else std::cout << "Expected native-clean failure: actual Host join completed; pipeline, layout, render pass, device, instance and runtime backing retained\n";
            const int result = ctx.report(grant->compute_unproved() ?
                "VulkanComputeTerminalRetention" : "VulkanPipelineTerminalRetention");
            std::cout.flush();
            std::cerr.flush();
            // Deliberately unresolved native children have no recovery protocol.
            // This isolated failure subprocess must not run owner destructors.
            std::_Exit(result ? result : 23);
        }
        require(ctx, grant->retired(retired.notification.connection), "exact Host retirement permits owner destruction after join");
        std::cout << "owner consumed retirement for token " << retired.notification.connection.value << " destroyed 1 unloaded 1\n";
    }
    //  No descriptor, notification handle or view is dereferenced after retirement.
    connections.progress();
    host::SLifecycleMessage duplicate;
    TEST_EXPECT(ctx, (!first.channel->read_preamble_control(duplicate) && !second.channel->read_preamble_control(duplicate)));
    state.finish.store(true, std::memory_order_release);
    require(ctx, await([&] { return package.execution_ended(); }), "finish remaining native execution");
    require(ctx, package.join_terminated_execution(), "join before fixture teardown");
    TEST_EXPECT(ctx, package.resources().wait_predicate.has_control());
    require(ctx, package.shutdown(), "shutdown after connection unpinning");
    TEST_EXPECT(ctx, !package.retains_execution());
    TEST_EXPECT(ctx, ((first.endpoint->failure.load() == threading::EEndpointFailure::none) &&
        (second.endpoint->failure.load() == threading::EEndpointFailure::none)));
}
}

int run_vulkan_terminal_peer()
{
    TTestContext ctx;
    SAllocationLedger ledger;
    memory::CMemoryAllocator allocator{ &ledger, &SAllocationLedger::allocate, &SAllocationLedger::free };
    memory::CMemoryContext memory{ allocator };
    {
        const tests::TMemoryContextScope scope{ &memory };
        vulkan_tests::CTerminalGrant grant;
        run_case(ctx, memory, ledger, ECase::native_exit, false, false, false, true, &grant);
    }
    TEST_EXPECT(ctx, memory.is_attribution_empty() && (ledger.allocated == ledger.freed));
    return ctx.report("VulkanBootstrap");
}

int run_vulkan_device_terminal_peer()
{
    TTestContext ctx;
    SAllocationLedger ledger;
    memory::CMemoryAllocator allocator{ &ledger, &SAllocationLedger::allocate, &SAllocationLedger::free };
    memory::CMemoryContext memory{ allocator };
    {
        const tests::TMemoryContextScope scope{ &memory };
        vulkan_tests::CTerminalGrant grant{ &ctx };
        run_case(ctx, memory, ledger, ECase::native_exit, false, false, false, true, &grant);
    }
    TEST_EXPECT(ctx, memory.is_attribution_empty() && (ledger.allocated == ledger.freed));
    return ctx.report("VulkanAudit");
}

int run_vulkan_pipeline_terminal_peer()
{
    TTestContext ctx;
    SAllocationLedger ledger;
    memory::CMemoryAllocator allocator{ &ledger, &SAllocationLedger::allocate, &SAllocationLedger::free };
    memory::CMemoryContext memory{ allocator };
    const tests::TMemoryContextScope scope{ &memory };
    vulkan_tests::CTerminalGrant grant{ &ctx, true };
    run_case(ctx, memory, ledger, ECase::native_exit, false, false, false, true, &grant);
    // The selected failure path must terminate inside run_case with retained
    // owner state. Returning here would falsely imply ordinary cleanup.
    std::_Exit(1);
}

int run_vulkan_session_terminal_peer()
{
    TTestContext ctx;
    SAllocationLedger ledger;
    memory::CMemoryAllocator allocator{ &ledger, &SAllocationLedger::allocate, &SAllocationLedger::free };
    memory::CMemoryContext memory{ allocator };
    const tests::TMemoryContextScope scope{ &memory };
    vulkan_tests::CTerminalGrant grant{ &ctx, false, true };
    run_case(ctx, memory, ledger, ECase::native_exit, false, false, false, true, &grant);
    std::_Exit(1);
}

int run_vulkan_compute_terminal_peer()
{
    TTestContext ctx;
    SAllocationLedger ledger;
    memory::CMemoryAllocator allocator{ &ledger, &SAllocationLedger::allocate, &SAllocationLedger::free };
    memory::CMemoryContext memory{ allocator };
    const tests::TMemoryContextScope scope{ &memory };
    vulkan_tests::CTerminalGrant grant{ &ctx, false, false, true };
    run_case(ctx, memory, ledger, ECase::native_exit, false, false, false, true, &grant);
    std::_Exit(1);
}

int run_connection_retention_tests(const char* const case_name)
{
    const bool bulk = std::strncmp(case_name, "bulk-", 5u) == 0;
    if (!bulk && (std::strncmp(case_name, "pod-", 4u) != 0))
    {
        std::cerr << "Unknown connection-retention case: " << case_name << '\n';
        return 1;
    }
    const char* const suffix = case_name + (bulk ? 5u : 4u);
    const bool structural = !bulk && (std::strcmp(suffix, "structural-operation") == 0);
    ECase scenario;
    if (std::strcmp(suffix, "quiescence") == 0) scenario = ECase::explicit_quiescence;
    else if (structural || (std::strcmp(suffix, "operation") == 0)) scenario = ECase::admitted_operation;
    else if (std::strcmp(suffix, "terminal") == 0) scenario = ECase::terminal;
    else if (std::strcmp(suffix, "exit") == 0) scenario = ECase::native_exit;
    else
    {
        std::cerr << "Unknown connection-retention case: " << case_name << '\n';
        return 1;
    }
    TTestContext ctx;
    SAllocationLedger ledger;
    memory::CMemoryAllocator allocator{ &ledger, &SAllocationLedger::allocate, &SAllocationLedger::free };
    memory::CMemoryContext memory{ allocator };
    {
        const tests::TMemoryContextScope scope{ &memory };
        run_case(ctx, memory, ledger, scenario, bulk, false, false, structural);
        if (scenario == ECase::explicit_quiescence)
        {
            TEST_EXPECT(ctx, memory.is_attribution_empty());
            ledger.count = 0u;
            run_case(ctx, memory, ledger, scenario, bulk, true);
        }
        else if (scenario == ECase::native_exit)
        {
            TEST_EXPECT(ctx, memory.is_attribution_empty());
            ledger.count = 0u;
            //  Keep the first run fully eligible for retirement so no peer
            //  guard masks missing joins. This second run checks that joining
            //  alone does not release pins before the peer relinquishes access.
            run_case(ctx, memory, ledger, scenario, bulk, false, true);
        }
    }
    TEST_EXPECT(ctx, memory.is_attribution_empty());
    TEST_EXPECT(ctx, (ledger.allocated == ledger.freed));
    return ctx.report("ConnectionRetention");
}
