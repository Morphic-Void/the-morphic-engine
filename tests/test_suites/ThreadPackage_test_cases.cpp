
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    ThreadPackage_test_cases.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    30 Nov 26
//
//  Native package preparation, join, retention and subscription contracts.

#include "tests/test_suites/ThreadPackage_test_cases.hpp"
#include "tests/environment/test_environment.hpp"
#include "tests/environment/test_paths.hpp"
#include "tests/support/thread_helpers.hpp"
#include "tests/support/module_preamble_fixture.hpp"
#include "tests/support/test_scopes.hpp"
#include "host/threading/CThreadPackage.hpp"
#include "host/runtime/host_restrictions.hpp"
#include "host/runtime/execution/client_record.hpp"
#include "framework/threading/CThreadContext.hpp"
#include "framework/threading/messages/message_errors.hpp"
#include "debug/service.hpp"
#include "system/system_context.hpp"
#include <atomic>
#include <chrono>
#include <cstring>
#include <thread>

namespace
{
using tests::TTestContext;
using Clock = std::chrono::steady_clock;
constexpr auto k_progress_limit = std::chrono::seconds(5);

template<typename F>
bool await(F&& condition)
{
    const auto end = Clock::now() + k_progress_limit;
    while (!condition())
    {
        if (Clock::now() >= end) return false;
        std::this_thread::yield();
    }
    return true;
}

//  A failed prerequisite can leave a native thread or callback live. Do not
//  unwind its stack-owned resources without a proven join. The parent records
//  the failure and bounds even a deadlock in the native join itself.
void require(TTestContext& ctx, const bool condition, const char* const description)
{
    ctx.expect(condition, description, __LINE__, __FILE__);
    if (!condition)
    {
        std::cerr << "ThreadPackage unsafe teardown avoided: " << description << std::endl;
        std::_Exit(1);
    }
}

//==============================================================================
//  Thread exit and allocation tracking
//==============================================================================

struct SExitGate
{
    std::atomic<bool> controller_ready{ false };
    std::atomic<bool> entered{ false }, release{ false }, completed{ false };
    std::atomic<bool> joining{ false }, returned{ false };
};

struct SExitTail
{
    SExitGate* gate{ nullptr };
    ~SExitTail()
    {
        if (!gate) return;
        gate->entered.store(true, std::memory_order_release);
        //  No allocation, thread creation or logging during native TLS teardown.
        //  The already-running controller and outer subprocess watchdog bound us.
        while (!gate->release.load(std::memory_order_acquire))
        {
            std::this_thread::yield();
        }
        gate->completed.store(true, std::memory_order_release);
    }
};

struct SAllocationLedger
{
    std::atomic<unsigned> allocated{ 0u }, freed{ 0u };
    std::atomic<bool> watch{ false }, premature_free{ false };
    SExitGate* gate{ nullptr };

    static void* MV_STD_ABI_CALL allocate(void* const cookie, const std::size_t alignment,
        const std::size_t bytes) noexcept
    {
        SAllocationLedger& self = *static_cast<SAllocationLedger*>(cookie);
        void* const result = tests::allocate_scalar_test_memory(nullptr, alignment, bytes);
        if (result) self.allocated.fetch_add(1u, std::memory_order_relaxed);
        return result;
    }
    static bool MV_STD_ABI_CALL free(void* const cookie, const std::size_t alignment,
        void* const pointer) noexcept
    {
        SAllocationLedger& self = *static_cast<SAllocationLedger*>(cookie);
        if (pointer)
        {
            if (self.watch.load(std::memory_order_acquire) &&
                !self.gate->completed.load(std::memory_order_acquire))
            {
                self.premature_free.store(true, std::memory_order_release);
            }
            self.freed.fetch_add(1u, std::memory_order_relaxed);
        }
        return tests::deallocate_scalar_test_memory(nullptr, alignment, pointer);
    }
};

struct SWorker
{
    bool reject_preparation{ false }, hold_terminal{ false }, use_tail{ false };
    std::atomic<bool> prepare_allowed{ false }, terminal{ false }, finish{ false };
    std::atomic<unsigned> entries{ 0u };
    SExitGate tail;

    static bool MV_STD_ABI_CALL prepare(void* const cookie, const thread_ids::id_type thread_id,
        void* const resources) noexcept
    {
        if (!tests::TThreadFixtureState<SWorker>::prepare(cookie, thread_id, resources))
        {
            return false;
        }
        SWorker& self = *static_cast<SWorker*>(cookie);
        if (self.use_tail)
        {
            static thread_local SExitTail tail;
            tail.gate = &self.tail;
        }
        if (!await([&] { return self.prepare_allowed.load(std::memory_order_acquire); }))
        {
            std::_Exit(2);
        }
        return !self.reject_preparation;
    }
    static std::uint32_t MV_STD_ABI_CALL run(void* const data) noexcept
    {
        SWorker& self = tests::TThreadFixtureState<SWorker>::get();
        self.entries.fetch_add(1u, std::memory_order_relaxed);
        if (self.hold_terminal)
        {
            threading::CThreadContext context{ *static_cast<threading::CThreadResources*>(data) };
            context.mark_exited();
            self.terminal.store(true, std::memory_order_release);
            if (!await([&] { return self.finish.load(std::memory_order_acquire); }))
            {
                std::_Exit(2);
            }
        }
        return 0u;
    }
};

void post_marker(TTestContext& ctx, threading::CThreadPackage& package)
{
    threading::CErasedPodMsg marker;
    marker.assign_payload(threading::UnrecognisedMsg{});
    require(ctx, package.post(marker), "buffer a marker before allowing preparation");
}

void read_marker(TTestContext& ctx, threading::CThreadPackage& package)
{
    //  The worker never consumes this queue. Consumer ownership is taken here
    //  only after native join proves that no worker can access it again.
    threading::CErasedPodMsg marker;
    TEST_EXPECT(ctx, package.resources().host_to_worker_msgs.read(marker));
    TEST_EXPECT(ctx, marker.is_payload_a<threading::UnrecognisedMsg>());
    TEST_EXPECT(ctx, !package.resources().host_to_worker_msgs.read(marker));
}

void expect_retained(TTestContext& ctx, threading::CThreadPackage& package,
    const modules::SHostExecutionContext& view)
{
    TEST_EXPECT(ctx, package.retains_execution());
    TEST_EXPECT(ctx, package.resources().wait_predicate.has_control());
    TEST_EXPECT(ctx, (package.resources().notification_pins == 1u));
    TEST_EXPECT(ctx, (package.resources().host_execution == &view));
}

void package_lifecycle(TTestContext& ctx, const bool reject_preparation)
{
    platform::system::CPerfCountConversion conversion;
    require(ctx, conversion.init(), "initialise package clock conversion");
    host::CHostRestrictions restrictions;
    threading::CNotification notification;
    modules::SHostExecutionContext view;
    view.restriction = restrictions.reader();
    view.subscription.value = 1u;
    SWorker state;
    state.reject_preparation = reject_preparation;
    state.hold_terminal = !reject_preparation;
    const threading::ThreadConfig config{ thread_ids::executive, module_ids::executable,
        platform::threading::EThreadPriority::Normal, &SWorker::run, &SWorker::prepare, &state };
    threading::CThreadPackage package{ config, conversion };
    require(ctx, package.install_host_execution(view, notification), "install package subscription");
    require(ctx, package.startup(), "create native package thread");
    post_marker(ctx, package);
    state.prepare_allowed.store(true, std::memory_order_release);
    if (!reject_preparation)
    {
        require(ctx, await([&] { return state.terminal.load(std::memory_order_acquire); }), "worker publishes terminal state");
        TEST_EXPECT(ctx, (package.query_state() == threading::EThreadRunState::Exited));
        TEST_EXPECT(ctx, !package.execution_ended());
        TEST_EXPECT(ctx, !package.join_terminated_execution());
        TEST_EXPECT(ctx, !package.retire_host_execution());
        expect_retained(ctx, package, view);
        state.finish.store(true, std::memory_order_release);
    }
    require(ctx, await([&] { return package.execution_ended(); }), "package publishes returned execution");
    TEST_EXPECT(ctx, (package.preparation() == (reject_preparation ? 2u : 1u)));
    TEST_EXPECT(ctx, (state.entries.load() == (reject_preparation ? 0u : 1u)));
    TEST_EXPECT(ctx, (package.query_state() == (reject_preparation ?
        threading::EThreadRunState::Failed : threading::EThreadRunState::Exited)));
    expect_retained(ctx, package, view);
    TEST_EXPECT(ctx, !package.shutdown()); // The subscription pin still owns wait control.
    require(ctx, package.join_terminated_execution(), "join ended package without retiring storage");
    expect_retained(ctx, package, view);
    read_marker(ctx, package);
    notification.reader().clear_pending();
    TEST_EXPECT(ctx, notification.endpoint().signal());
    require(ctx, package.retire_host_execution(), "retire joined package subscription");
    TEST_EXPECT(ctx, (package.resources().notification_pins == 0u));
    TEST_EXPECT(ctx, (package.resources().host_execution == nullptr));
    TEST_EXPECT(ctx, package.retains_execution());
    require(ctx, package.shutdown(), "release joined package resources");
    TEST_EXPECT(ctx, !package.retains_execution());
    TEST_EXPECT(ctx, !package.resources().wait_predicate.has_control());
    TEST_EXPECT(ctx, package.shutdown());
}

//==============================================================================
//  Join paths and subscriber lifetime
//==============================================================================

enum class EJoinPath { join, retire, shutdown, failed_preparation };

void native_exit(TTestContext& ctx, SAllocationLedger& ledger, const EJoinPath path)
{
    platform::system::CPerfCountConversion conversion;
    require(ctx, conversion.init(), "initialise native-exit clock conversion");
    host::CHostRestrictions restrictions;
    threading::CNotification notification;
    modules::SHostExecutionContext view;
    view.restriction = restrictions.reader();
    view.subscription.value = 2u;
    SWorker state;
    state.use_tail = true;
    state.reject_preparation = path == EJoinPath::failed_preparation;
    ledger.gate = &state.tail;
    const threading::ThreadConfig config{ thread_ids::executive, module_ids::executable,
        platform::threading::EThreadPriority::Normal, &SWorker::run, &SWorker::prepare, &state };
    threading::CThreadPackage package{ config, conversion };
    if (path != EJoinPath::shutdown)
    {
        require(ctx, package.install_host_execution(view, notification), "install native-exit subscription");
    }
    //  Confirm controller entry before launching the worker. Thread construction
    //  alone does not prevent Windows TLS teardown from blocking helper startup.
    std::thread controller([&] {
        state.tail.controller_ready.store(true, std::memory_order_release);
        if (!await([&] { return state.tail.joining.load(std::memory_order_acquire); }))
        {
            std::_Exit(2);
        }
        const auto end = Clock::now() + std::chrono::milliseconds(250);
        while (!state.tail.returned.load(std::memory_order_acquire) && (Clock::now() < end))
        {
            std::this_thread::yield();
        }
        state.tail.release.store(true, std::memory_order_release);
    });
    require(ctx, await([&] { return state.tail.controller_ready.load(std::memory_order_acquire); }),
        "controller enters before native worker startup");
    require(ctx, package.startup(), "create native-exit worker");
    post_marker(ctx, package);
    state.prepare_allowed.store(true, std::memory_order_release);
    require(ctx, await([&] { return state.tail.entered.load(std::memory_order_acquire); }), "worker enters native exit gate");
    TEST_EXPECT(ctx, package.execution_ended());
    TEST_EXPECT(ctx, (package.preparation() == (state.reject_preparation ? 2u : 1u)));
    TEST_EXPECT(ctx, (state.entries.load() == (state.reject_preparation ? 0u : 1u)));
    TEST_EXPECT(ctx, package.retains_execution());
    TEST_EXPECT(ctx, !state.tail.completed.load(std::memory_order_acquire));
    if (path != EJoinPath::shutdown) expect_retained(ctx, package, view);
    const unsigned frees_before = ledger.freed.load();
    ledger.watch.store(true, std::memory_order_release);
    state.tail.joining.store(true, std::memory_order_release);
    bool joined = false;
    switch (path)
    {
        case EJoinPath::join:
        {
            joined = package.join_terminated_execution();
            break;
        }
        case EJoinPath::retire:
        case EJoinPath::failed_preparation:
        {
            joined = package.retire_host_execution();
            break;
        }
        case EJoinPath::shutdown:
        {
            joined = package.shutdown();
            break;
        }
    }
    //  Snapshot BEFORE the controller sees the return and BEFORE joining it.
    //  Otherwise cleanup synchronization could hide a bypassed package join.
    const bool exit_completed_at_return = state.tail.completed.load(std::memory_order_acquire);
    state.tail.returned.store(true, std::memory_order_release);
    require(ctx, joined, "native join path succeeds");
    require(ctx, exit_completed_at_return, "native exit completed before join path returned");
    controller.join();
    TEST_EXPECT(ctx, !ledger.premature_free.load(std::memory_order_acquire));
    if (path == EJoinPath::join)
    {
        expect_retained(ctx, package, view);
        TEST_EXPECT(ctx, (ledger.freed.load() == frees_before));
        require(ctx, package.retire_host_execution(), "retire after explicit native join");
    }
    if (path != EJoinPath::shutdown)
    {
        TEST_EXPECT(ctx, (package.resources().notification_pins == 0u));
        TEST_EXPECT(ctx, (package.resources().host_execution == nullptr));
        TEST_EXPECT(ctx, package.resources().wait_predicate.has_control());
        TEST_EXPECT(ctx, (ledger.freed.load() == frees_before));
        read_marker(ctx, package);
        require(ctx, package.shutdown(), "shutdown after joined retirement");
    }
    TEST_EXPECT(ctx, !package.retains_execution());
    TEST_EXPECT(ctx, !package.resources().wait_predicate.has_control());
    TEST_EXPECT(ctx, (ledger.freed.load() > frees_before));
    ledger.watch.store(false, std::memory_order_release);
    ledger.gate = nullptr;
}

struct SSubscriber
{
    const modules::SHostExecutionContext* view{ nullptr };
    platform::threading::CPlatformThreadId created_on, destroyed_on;
    std::atomic<std::uint32_t> revision{ 0u }, depth{ 0u };
    bool initial_notification{ false }, stopping{ false }, valid{ true };
    unsigned destroyed{ 0u };

    static modules::EExecutionStatus MV_STD_ABI_CALL create(const modules::SExecutionContext* const context,
        void** const runtime) noexcept
    {
        SSubscriber& self = *static_cast<SSubscriber*>(context->creation_context);
        self.view = context->execution;
        self.created_on = platform::threading::query_current_thread_id();
        self.initial_notification = self.view && self.view->notification.pending();
        *runtime = &self;
        return self.view ? modules::EExecutionStatus::success : modules::EExecutionStatus::failed;
    }
    static modules::EExecutionStatus MV_STD_ABI_CALL handle(void* const runtime,
        const modules::SInvocation* const invocation, modules::SExecutionProgress* const progress) noexcept
    {
        SSubscriber& self = *static_cast<SSubscriber*>(runtime);
        if (invocation->event == modules::EExecutionEvent::stop) self.stopping = true;
        *progress = {};
        progress->ready = self.stopping ? 0u : 1u;
        progress->work_complete = self.stopping ? 1u : 0u;
        if (self.stopping || (invocation->event != modules::EExecutionEvent::service_async))
        {
            return modules::EExecutionStatus::success;
        }
        modules::SHostRestrictionSnapshot snapshot;
        const modules::ERestrictionRead result = self.view->restriction.read(snapshot);
        if (result == modules::ERestrictionRead::retry)
        {
            progress->next_wake_ns = 1000000u;
        }
        else if (result == modules::ERestrictionRead::success)
        {
            self.depth.store(snapshot.depth, std::memory_order_relaxed);
            self.revision.store(snapshot.revision, std::memory_order_release);
        }
        else
        {
            self.valid = false;
            return modules::EExecutionStatus::failed;
        }
        return modules::EExecutionStatus::success;
    }
    static modules::EExecutionStatus MV_STD_ABI_CALL destroy(void* const runtime) noexcept
    {
        SSubscriber& self = *static_cast<SSubscriber*>(runtime);
        self.destroyed_on = platform::threading::query_current_thread_id();
        ++self.destroyed;
        return modules::EExecutionStatus::success;
    }
};

void subscription(TTestContext& ctx)
{
    platform::system::CPerfCountConversion conversion;
    require(ctx, conversion.init(), "initialise subscription clock conversion");
    platform::threading::COwnerWait owner;
    require(ctx, (owner.initialise().code == platform::threading::EWaitError::none), "initialise subscription owner wake");
    host::CHostRestrictions restrictions;
    modules::CBoundModule binding;
    modules::SBoundModuleTestAccess::install(binding); // Existing binding fixture; no Host friendship.
    SSubscriber state;
    const threading::ThreadConfig config{ thread_ids::executive, module_ids::executable };
    threading::CThreadPackage package{ config, conversion };
    host::SClientRecord client{ module_ids::executable, 893u, &package, { 894u } };
    client.owner_wake = owner.endpoint();
    modules::SExecutionV1 execution;
    execution.create = &SSubscriber::create;
    execution.handle = &SSubscriber::handle;
    execution.destroy = &SSubscriber::destroy;
    require(ctx, client.initialise_execution(binding, execution, &state), "initialise subscription preamble");
    require(ctx, client.install_host_execution(restrictions.reader()), "install client subscription");
    require(ctx, package.startup(), "start subscribed native execution");
    unsigned ready = 0u, closed = 0u, sealed = 0u;
    const auto drain = [&] {
        host::SLifecycleMessage message;
        while (client.channel->read_host_control(message))
        {
            host::SLifecycleMessage reply;
            switch (message.operation)
            {
                case host::ELifecycle::ready:
                {
                    ++ready;
                    break;
                }
                case host::ELifecycle::close_provider_admission:
                {
                    ++closed;
                    reply.operation = host::ELifecycle::provider_admission_closed;
                    require(ctx, client.channel->host_control(reply), "acknowledge closed provider admission");
                    break;
                }
                case host::ELifecycle::seal:
                {
                    ++sealed;
                    TEST_EXPECT(ctx, ((message.frontier.pods == 0u) && (message.frontier.owners == 0u)));
                    reply.operation = host::ELifecycle::sealed;
                    require(ctx, client.channel->host_control(reply), "grant seal after empty ingress");
                    break;
                }
                default:
                {
                    require(ctx, false, "unexpected subscription lifecycle message");
                    break;
                }
            }
        }
    };
    require(ctx, await([&] { drain(); return ready != 0u; }), "subscribed execution becomes ready");
    require(ctx, restrictions.begin_invocation({ 894u }, true), "begin restriction invocation");
    const modules::SRestrictionEnterResult scope = restrictions.enter({ 5u });
    require(ctx, (scope.status == modules::ERestrictionStatus::success), "enter restriction scope");
    const std::uint32_t restricted_revision = restrictions.revision();
    require(ctx, client.signal_restriction(restricted_revision), "notify restriction revision");
    require(ctx, await([&] { drain(); return state.revision.load(std::memory_order_acquire) == restricted_revision; }), "subscriber observes restricted revision");
    TEST_EXPECT(ctx, (state.depth.load() == 1u));
    require(ctx, (restrictions.leave(scope.scope) == modules::ERestrictionStatus::success), "leave restriction scope");
    require(ctx, restrictions.end_invocation(), "end restriction invocation");
    const std::uint32_t resumed_revision = restrictions.revision();
    require(ctx, client.signal_restriction(resumed_revision), "notify resumed revision");
    require(ctx, await([&] { drain(); return state.revision.load(std::memory_order_acquire) == resumed_revision; }), "subscriber observes resumed revision");
    TEST_EXPECT(ctx, (state.depth.load() == 0u));
    TEST_EXPECT(ctx, client.subscription_live);
    TEST_EXPECT(ctx, !client.retire_host_execution(false));
    client.request_exit();
    require(ctx, await([&] { drain(); return package.execution_ended(); }), "subscription completes shutdown protocol");
    //  Establish the component driver's drain proof from actual terminal state
    //  and empty queues, rather than fabricating a native-return observation.
    drain();
    threading::CErasedPodMsg unexpected;
    TEST_EXPECT(ctx, !client.read(unexpected));
    client.terminal_before_drain = true;
    client.incoming_drained = true;
    TEST_EXPECT(ctx, ((ready == 1u) && (closed == 1u) && (sealed == 1u)));
    TEST_EXPECT(ctx, !package.shutdown());
    require(ctx, package.join_terminated_execution(), "join subscriber before reading callback state");
    TEST_EXPECT(ctx, state.initial_notification);
    TEST_EXPECT(ctx, state.valid);
    TEST_EXPECT(ctx, (state.destroyed == 1u));
    TEST_EXPECT(ctx, ((state.created_on == state.destroyed_on) &&
        (state.created_on != platform::threading::query_current_thread_id())));
    TEST_EXPECT(ctx, (client.preamble->destroyed() && !client.preamble->failed()));
    TEST_EXPECT(ctx, client.subscription_live);
    expect_retained(ctx, package, client.host_execution);
    require(ctx, client.retire_host_execution(false), "retire joined and drained subscriber");
    TEST_EXPECT(ctx, !client.subscription_live);
    TEST_EXPECT(ctx, (package.resources().notification_pins == 0u));
    TEST_EXPECT(ctx, (package.resources().host_execution == nullptr));
    require(ctx, package.shutdown(), "release subscriber package");
}

//  Observe the real service without adding any instrumentation to Host or AI.
void ai_idle(TTestContext& ctx, SAllocationLedger& ledger)
{
    TInstance<debug_system::CDebugServiceState> debug = TInstance<debug_system::CDebugServiceState>::create();
    const std::string log = test_environment::test_log_path("AIIdle");
    const std::string direct = test_environment::test_log_path("AIIdle_direct");
    require(ctx, (debug && debug->configure_log_paths(log.c_str(), direct.c_str()) && debug->open_logs() &&
        debug->start({ thread_ids::debug_service, "ai_idle" })), "start AI debug service");
    constexpr system_ids::id_type address = system_ids::ops::make_system_id(module_ids::ai, thread_ids::ai);
    memory::CMemoryAllocator allocator{ &ledger, &SAllocationLedger::allocate, &SAllocationLedger::free, address };
    memory::CMemoryContext memory{ allocator, address };
    modules::CBoundModule binding;
    const modules::SAdvertisedIdentity host_identity{ module_ids::executable,
        { modules::k_binding_abi_major, 0u }, modules::k_binding_abi_major, modules::k_binding_abi_major };
    const std::string filename = test_environment::binary_path(test_environment::module_filename("MorphicAI").c_str());
    const platform::path::NativePath path = platform::path::makeNativePath(filename.c_str());
    require(ctx, (path.is_ready() && binding.bind(path, module_ids::ai,
        modules::implementation_identity(module_ids::ai, "ai.main"), host_identity) &&
        binding.install(test_environment::system_registry_view(), module_ids::ai, &memory,
            system_context::sequence_counter, debug.operator->())), "install AI module");
    modules::SExecutionV1 coordinator;
    require(ctx, ((binding.query_execution(coordinator) == modules::EBindingResult::success) &&
        !coordinator.create && coordinator.initial_child), "AI uses the standard coordinator");
    const modules::SChildExecution& child = *coordinator.initial_child;
    require(ctx, ((child.thread == thread_ids::ai) && child.descriptor && child.descriptor->is_valid() &&
        child.descriptor->create && !child.descriptor->wait), "AI selects a dedicated engine-wait child");

    platform::threading::COwnerWait owner;
    require(ctx, (owner.initialise().code == platform::threading::EWaitError::none), "initialise AI owner wake");
    const threading::ThreadConfig config{ child.thread, module_ids::ai, child.priority };
    threading::CThreadPackage package{ config, {} };
    host::SClientRecord client{ module_ids::ai, 71u, &package, { 72u } };
    client.owner_wake = owner.endpoint();
    require(ctx, client.initialise_execution(binding, *child.descriptor, child.context), "install AI preamble");
    require(ctx, package.startup(), "start AI child");
    //  Reading readiness signals returned capacity. Leave it queued until the
    //  idle sample ends, then confirm that the engine wake resumes the child.
    require(ctx, await([&] {
        return (client.channel->lifecycle.to_host.readable_count() == 1u) &&
            (package.query_state() == threading::EThreadRunState::Waiting);
    }), "AI parks after reporting readiness");
    const std::uint32_t heartbeat = package.resources().control_state.query_heartbeat_epoch();
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    const std::uint32_t after = package.resources().control_state.query_heartbeat_epoch();
    TEST_EXPECT(ctx, ((package.query_state() == threading::EThreadRunState::Waiting) && (after == heartbeat)));
    std::cout << "AI idle 250 ms, heartbeat " << heartbeat << " -> " << after << '\n';
    const auto receive = [&](const host::ELifecycle expected)
    {
        host::SLifecycleMessage message;
        require(ctx, (await([&] { return client.channel->read_host_control(message); }) &&
            (message.operation == expected)), "expected AI lifecycle control");
    };
    receive(host::ELifecycle::ready);
    require(ctx, await([&] {
        return (package.resources().control_state.query_heartbeat_epoch() != after) &&
            (package.query_state() == threading::EThreadRunState::Waiting);
    }), "AI wakes and parks again");
    client.request_exit();
    receive(host::ELifecycle::close_provider_admission);
    require(ctx, client.channel->host_control({ host::ELifecycle::provider_admission_closed }), "close AI admission");
    receive(host::ELifecycle::seal);
    require(ctx, client.channel->host_control({ host::ELifecycle::sealed }), "grant AI seal");
    require(ctx, (await([&] { return package.execution_ended(); }) && package.join_terminated_execution()), "join AI");
    TEST_EXPECT(ctx, (client.preamble->destroyed() && !client.preamble->failed() && memory.is_attribution_empty()));
    require(ctx, package.shutdown(), "release AI package");
    require(ctx, binding.unbind(), "unbind AI module");
    TEST_EXPECT(ctx, debug->stop());
}
}

int run_thread_package_tests(const char* const case_name)
{
    TTestContext ctx;
    SAllocationLedger ledger;
    memory::CMemoryAllocator allocator{ &ledger, &SAllocationLedger::allocate, &SAllocationLedger::free };
    memory::CMemoryContext memory{ allocator };
    {
        const tests::TMemoryContextScope scope{ &memory };
        if (std::strcmp(case_name, "preparation") == 0) package_lifecycle(ctx, true);
        else if (std::strcmp(case_name, "terminal") == 0) package_lifecycle(ctx, false);
        else if (std::strcmp(case_name, "join-exit") == 0) native_exit(ctx, ledger, EJoinPath::join);
        else if (std::strcmp(case_name, "retire-exit") == 0) native_exit(ctx, ledger, EJoinPath::retire);
        else if (std::strcmp(case_name, "shutdown-exit") == 0) native_exit(ctx, ledger, EJoinPath::shutdown);
        else if (std::strcmp(case_name, "prepare-exit") == 0) native_exit(ctx, ledger, EJoinPath::failed_preparation);
        else if (std::strcmp(case_name, "subscription") == 0) subscription(ctx);
        else if (std::strcmp(case_name, "ai-idle") == 0) ai_idle(ctx, ledger);
        else
        {
            std::cerr << "Unknown thread-package case: " << case_name << '\n';
            return 1;
        }
    }
    TEST_EXPECT(ctx, memory.is_attribution_empty());
    TEST_EXPECT(ctx, (ledger.allocated.load() == ledger.freed.load()));
    return ctx.report("ThreadPackage");
}
