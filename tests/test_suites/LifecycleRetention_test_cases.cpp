
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    LifecycleRetention_test_cases.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    30 Nov 26
//
//  Real pumped preambles retain blocked acknowledgements and reject stale controls.

#include "tests/test_suites/LifecycleRetention_test_cases.hpp"
#include "tests/support/test_context.hpp"
#include "tests/support/test_scopes.hpp"
#include "tests/support/module_preamble_fixture.hpp"
#include "host/runtime/execution/direct_connections.hpp"
#include "host/runtime/host_restrictions.hpp"
#include <cstring>

#if MV_PLATFORM_WINDOWS
#include "platform/windows_include.hpp"
#else
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace
{
using tests::TTestContext;

void require(TTestContext& ctx, const bool condition, const char* const description)
{
    ctx.expect(condition, description, __LINE__, __FILE__);
    if (!condition)
    {
        std::cerr << "LifecycleRetention prerequisite: " << description << std::endl;
        std::_Exit(1);
    }
}

//==============================================================================
//  Guard pages and allocation tracking
//==============================================================================

//  No production pointer is poisoned or retained after its lifetime. An ignored
//  install must not read this test-owned inaccessible mapping, even speculatively
//  in the C++ control flow. The separate guard-read control verifies protection.
struct SGuardPage
{
    void* address{ nullptr };
    std::size_t bytes{ 0u };
    explicit SGuardPage(TTestContext& ctx)
    {
#if MV_PLATFORM_WINDOWS
        SYSTEM_INFO information{};
        GetSystemInfo(&information);
        bytes = information.dwPageSize;
        address = VirtualAlloc(nullptr, bytes, (MEM_RESERVE | MEM_COMMIT), PAGE_NOACCESS);
#else
        const long page_size = sysconf(_SC_PAGESIZE);
        require(ctx, (page_size > 0), "query guard page size");
        bytes = static_cast<std::size_t>(page_size);
        address = mmap(nullptr, bytes, PROT_NONE, (MAP_PRIVATE | MAP_ANONYMOUS), -1, 0);
        if (address == MAP_FAILED) address = nullptr;
#endif
        require(ctx, (address != nullptr), "allocate unreadable descriptor page");
    }
    void release(TTestContext& ctx)
    {
#if MV_PLATFORM_WINDOWS
        require(ctx, (VirtualFree(address, 0u, MEM_RELEASE) != 0), "release descriptor page");
#else
        require(ctx, (munmap(address, bytes) == 0), "release descriptor page");
#endif
        address = nullptr;
    }
};

struct SAllocations
{
    struct SBlock { void* pointer{ nullptr }; bool released{ false }; };
    SBlock backing[16];
    unsigned count{ 0u }, allocated{ 0u }, freed{ 0u };
    bool capture{ false };
    static void* MV_STD_ABI_CALL allocate(void* const cookie, const std::size_t alignment,
        const std::size_t bytes) noexcept
    {
        SAllocations& self = *static_cast<SAllocations*>(cookie);
        void* const pointer = tests::allocate_scalar_test_memory(nullptr, alignment, bytes);
        if (pointer)
        {
            ++self.allocated;
            if (self.capture)
            {
                if (self.count == 16u) std::_Exit(2);
                self.backing[self.count++] = { pointer, false };
            }
        }
        return pointer;
    }
    static bool MV_STD_ABI_CALL free(void* const cookie, const std::size_t alignment,
        void* const pointer) noexcept
    {
        SAllocations& self = *static_cast<SAllocations*>(cookie);
        if (pointer)
        {
            ++self.freed;
            for (unsigned index = 0u; index < self.count; ++index)
            {
                if (self.backing[index].pointer == pointer) self.backing[index].released = true;
            }
        }
        return tests::deallocate_scalar_test_memory(nullptr, alignment, pointer);
    }
    bool live() const noexcept
    {
        for (unsigned index = 0u; index < count; ++index)
        {
            if (backing[index].released) return false;
        }
        return count != 0u;
    }
    bool released() const noexcept
    {
        for (unsigned index = 0u; index < count; ++index)
        {
            if (!backing[index].released) return false;
        }
        return count != 0u;
    }
};

//==============================================================================
//  Module installation and retention
//==============================================================================

struct SModule
{
    TTestContext* test{ nullptr };
    const modules::SExecutionContext* context{ nullptr };
    system_ids::id_type first{}, second{};
    connections::SToken token;
    modules::SConnectionQuery query;
    unsigned participation{ 0u }, offers{ 0u }, available{ 0u }, closing{ 0u }, retired{ 0u }, results{ 0u }, destroyed{ 0u };
    bool bulk{ false }, request{ false }, allow_ack{ true }, closed{ false }, acknowledged{ false }, stopping{ false };

    void submit(const modules::SExecutionIntent& intent)
    {
        require(*test, modules::accepted(context->communication->submit(intent)), "callback intent accepted");
    }
    static modules::EExecutionStatus MV_STD_ABI_CALL create(const modules::SExecutionContext* const context,
        void** const runtime) noexcept
    {
        SModule& self = *static_cast<SModule*>(context->creation_context);
        self.context = context;
        *runtime = &self;
        return modules::EExecutionStatus::success;
    }
    static modules::EExecutionStatus MV_STD_ABI_CALL handle(void* const runtime,
        const modules::SInvocation* const invocation, modules::SExecutionProgress* const progress) noexcept
    {
        SModule& self = *static_cast<SModule*>(runtime);
        modules::SExecutionIntent intent;
        switch (invocation->event)
        {
            case modules::EExecutionEvent::start:
            {
                intent.kind = modules::SExecutionIntent::EKind::participate;
                intent.correlation = 0;
                self.submit(intent);
                break;
            }
            case modules::EExecutionEvent::participation:
            {
                require(*self.test, (invocation->notification.connection_status == connections::EStatus::success), "participation succeeded");
                ++self.participation;
                break;
            }
            case modules::EExecutionEvent::connection_offered:
            {
                self.token = invocation->notification.connection;
                ++self.offers;
                self.closed = self.acknowledged = false;
                intent.kind = modules::SExecutionIntent::EKind::consent;
                intent.connection = self.token;
                intent.decision = connections::EStatus::success;
                self.submit(intent);
                break;
            }
            case modules::EExecutionEvent::connection_available:
            {
                ++self.available;
                break;
            }
            case modules::EExecutionEvent::connection_closing:
            {
                ++self.closing;
                self.closed = true;
                break;
            }
            case modules::EExecutionEvent::connection_retired:
            {
                ++self.retired;
                self.closed = false;
                break;
            }
            case modules::EExecutionEvent::connection_result:
            {
                require(*self.test, (invocation->notification.connection_status == connections::EStatus::success), "connection result succeeded");
                ++self.results;
                break;
            }
            case modules::EExecutionEvent::stop:
            {
                self.stopping = true;
                break;
            }
            default:
            {
                break;
            }
        }
        if (self.request)
        {
            self.request = false;
            intent = {};
            intent.kind = modules::SExecutionIntent::EKind::connect;
            intent.correlation = static_cast<std::int32_t>(self.results + 1u);
            intent.first = self.first;
            intent.second = self.second;
            if (self.bulk) intent.bulk = { 129u, module_ids::executive };
            self.submit(intent);
        }
        if (self.closed && self.allow_ack && !self.acknowledged)
        {
            intent = {};
            intent.kind = modules::SExecutionIntent::EKind::connection_quiescent;
            intent.connection = self.token;
            self.submit(intent);
            self.acknowledged = true;
        }
        self.query = self.context->communication->query({ modules::SDestination::EKind::connection, {}, self.token });
        *progress = {};
        progress->ready = 1u;
        progress->work_complete = self.stopping ? 1u : 0u;
        return modules::EExecutionStatus::success;
    }
    static modules::EExecutionStatus MV_STD_ABI_CALL destroy(void* const runtime) noexcept
    {
        ++static_cast<SModule*>(runtime)->destroyed;
        return modules::EExecutionStatus::success;
    }
};

struct SFixture
{
    TTestContext& test;
    SAllocations& allocations;
    platform::threading::COwnerWait wake;
    modules::CBoundModule binding;
    SModule a, b;
    host::SClientRecord first{ module_ids::executive, 951u, nullptr, { 1951u } };
    host::SClientRecord second{ module_ids::rendering, 952u, nullptr, { 1952u } };
    host::CHostRestrictions restrictions;
    host::CDirectConnections connections;
    std::uint64_t ticks{ 0u };
    unsigned acknowledgements[2]{};
    static constexpr std::int32_t k_padding = -991;

    static platform::threading::WaitError clock(void* const cookie, std::uint64_t& now) noexcept
    {
        //  Deterministic monotonic time: no wall-clock diagnostic expiry can
        //  change the blocked work_pending observation under a slow CI runner.
        now = ++*static_cast<std::uint64_t*>(cookie);
        return {};
    }
    SFixture(TTestContext& ctx, memory::CMemoryContext& memory, SAllocations& ledger, const bool bulk)
        : test{ ctx }, allocations{ ledger }
    {
        require(test, (wake.initialise().code == platform::threading::EWaitError::none), "initialise lifecycle wake");
        //  Reuse the retained in-process binding shim unchanged. No connection
        //  state, preamble internals or worker lifetime is fabricated.
        modules::SBoundModuleTestAccess::install(binding);
        a.test = b.test = &test;
        a.bulk = b.bulk = bulk;
        a.first = b.first = system_ids::ops::make_system_id(first.module, thread_ids::host);
        a.second = b.second = system_ids::ops::make_system_id(second.module, thread_ids::host);
        initialise(first, a, memory);
        initialise(second, b, memory);
        turns();
        require(test, ((a.participation == 1u) && (b.participation == 1u)), "both preambles participated");
    }
    void initialise(host::SClientRecord& client, SModule& state, memory::CMemoryContext& memory)
    {
        client.owner_wake = wake.endpoint();
        client.endpoint->owner_wake = wake.endpoint();
        client.endpoint->control_state.install_owner_wake(wake.endpoint());
        client.endpoint->identity = client.identity;
        client.endpoint->instance = client.instance;
        require(test, client.channel.emplace(*client.endpoint), "construct lifecycle channel");
        require(test, client.channel->initialise(memory, 32u, 4u), "initialise small lifecycle channel");
        require(test, client.endpoint->worker_to_host_owned_msgs.initialise(0u), "initialise empty owner lane");
        modules::SExecutionV1 execution;
        execution.create = &SModule::create;
        execution.handle = &SModule::handle;
        execution.destroy = &SModule::destroy;
        require(test, client.preamble.emplace(*client.endpoint, *client.channel, binding, execution, memory,
            &state, platform::threading::SAwakeClock{ &ticks, &clock }), "construct real preamble");
        require(test, client.preamble->activate(), "activate pumped preamble");
    }
    void drain(host::SClientRecord& client)
    {
        host::SLifecycleMessage message;
        while (client.channel->read_host_control(message))
        {
            if (message.correlation == k_padding)
            {
                require(test, (message.operation == host::ELifecycle::activated), "discard only identified pressure padding");
                continue;
            }
            switch (message.operation)
            {
                case host::ELifecycle::ready:
                {
                    break;
                }
                case host::ELifecycle::participate:
                {
                    connections.register_client(client, message.correlation);
                    break;
                }
                case host::ELifecycle::connect:
                {
                    host::SDirectRequest request;
                    request.first = message.first_address;
                    request.second = message.second_address;
                    request.bulk = message.notification.bulk;
                    request.pod_admission = message.notification.pod_admission;
                    if (request.bulk.is_bulk()) request.bulk_peer = second.module;
                    connections.request(client, &first, &second, request, message.correlation, restrictions.reader());
                    break;
                }
                case host::ELifecycle::decision:
                {
                    allocations.capture = true;
                    connections.decision(client, message.notification.connection, message.notification.connection_status);
                    allocations.capture = false;
                    break;
                }
                case host::ELifecycle::installed:
                {
                    connections.ready(client, message.notification.connection);
                    break;
                }
                case host::ELifecycle::activated:
                {
                    connections.activated(client, message.notification.connection);
                    break;
                }
                case host::ELifecycle::close:
                {
                    connections.close(client, message.notification.connection, message.notification.connection_status);
                    break;
                }
                case host::ELifecycle::quiescent:
                {
                    ++acknowledgements[(&client == &first) ? 0u : 1u];
                    connections.quiescent(client, message.notification.connection);
                    break;
                }
                case host::ELifecycle::close_provider_admission:
                case host::ELifecycle::seal:
                {
                    host::SLifecycleMessage reply;
                    reply.operation = (message.operation == host::ELifecycle::seal) ? host::ELifecycle::sealed : host::ELifecycle::provider_admission_closed;
                    require(test, client.channel->host_control(reply), "acknowledge empty shutdown frontier");
                    break;
                }
                default:
                {
                    require(test, false, "unexpected lifecycle output");
                    break;
                }
            }
        }
    }
    void turns()
    {
        for (unsigned turn = 0u; turn < 16u; ++turn)
        {
            first.preamble->process();
            second.preamble->process();
            drain(first);
            drain(second);
            first.flush_controls();
            second.flush_controls();
            connections.progress();
            //  Fail before another preamble turn can touch backing reclaimed
            //  by a broken coordinator while either acknowledgement is absent.
            if ((allocations.count != 0u) && ((acknowledgements[0] < a.offers) || (acknowledgements[1] < b.offers)))
            {
                retained();
            }
        }
        require(test, (!first.preamble->failed() && !second.preamble->failed() && !connections.failed()), "healthy lifecycle progression");
    }
    void retained()
    {
        require(test, (!connections.empty() && allocations.live()), "backing retained until delivered quiescence");
        require(test, ((first.endpoint->notification_pins == 1u) && (second.endpoint->notification_pins == 1u)), "pins retained until delivered quiescence");
    }
    void stale(const connections::SToken token, const host::ELifecycle operation, const SGuardPage& page)
    {
        host::SLifecycleMessage message;
        message.operation = operation;
        message.notification.connection = token;
        message.descriptor = static_cast<const host::SDirectEndpointDescriptor*>(page.address);
        require(test, first.channel->host_control(message), "enqueue stale lifecycle control");
        if (operation == host::ELifecycle::install)
        {
            std::cerr << "LifecycleRetention stale install armed" << std::endl;
        }
        first.preamble->process();
        require(test, !first.preamble->failed(), "stale control ignored without failure");
    }
    void stop()
    {
        first.preamble->request_stop(modules::EExecutionStop::requested);
        second.preamble->request_stop(modules::EExecutionStop::requested);
        turns();
        require(test, (first.preamble->destroyed() && second.preamble->destroyed() && (a.destroyed == 1u) && (b.destroyed == 1u)), "both pumped runtimes destroyed once");
    }
};

void run_case(TTestContext& ctx, memory::CMemoryContext& memory, SAllocations& ledger,
    const bool bulk, const char* const scenario, const SGuardPage& page)
{
    SFixture fixture{ ctx, memory, ledger, bulk };
    fixture.a.request = true;
    fixture.turns();
    require(ctx, ((fixture.a.results == 1u) && (fixture.a.available == 1u) && (fixture.b.available == 1u) &&
        fixture.a.query.active && fixture.b.query.active), "initial connection active through facades");
    const connections::SToken old = fixture.a.token;
    fixture.a.allow_ack = false;
    fixture.connections.close(fixture.first, old, connections::EStatus::cancelled);
    fixture.turns();
    fixture.retained();
    require(ctx, ((fixture.a.closing == 1u) && (fixture.b.closing == 1u) &&
        (fixture.acknowledgements[0] == 0u) && (fixture.acknowledgements[1] == 1u)), "only peer quiescence delivered");
    host::SLifecycleMessage padding;
    padding.operation = host::ELifecycle::activated;
    padding.correlation = SFixture::k_padding;
    const std::uint32_t padding_count = fixture.first.channel->lifecycle.to_host.writable_count();
    require(ctx, (padding_count != 0u), "empty lifecycle lane has capacity");
    for (std::uint32_t index = 0u; index < padding_count; ++index)
    {
        require(ctx, fixture.first.channel->preamble_control(padding), "fill quiescence output lane");
    }
    require(ctx, !fixture.first.channel->preamble_control(padding), "lifecycle lane really full");
    fixture.a.allow_ack = true;
    fixture.first.preamble->process();
    require(ctx, fixture.a.acknowledged, "module relinquished its connection");
    fixture.retained();
    require(ctx, !fixture.first.preamble->work_pending(), "blocked quiescence does not spin");
    if (std::strcmp(scenario, "closing") == 0)
    {
        fixture.stale(old, host::ELifecycle::install, page);
        fixture.stale(old, host::ELifecycle::activate, page);
        require(ctx, ((fixture.a.available == 1u) && !fixture.a.query.active), "stale closing controls do not reactivate");
    }
    fixture.first.preamble->process();
    require(ctx, !fixture.first.preamble->work_pending(), "blocked retry remains parked");
    host::SLifecycleMessage discarded;
    require(ctx, (fixture.first.channel->read_host_control(discarded) && (discarded.correlation == SFixture::k_padding)), "free exactly one output slot");
    require(ctx, fixture.first.preamble->work_pending(), "quiescence becomes runnable when capacity returns");
    fixture.first.preamble->process();
    fixture.retained(); // Publication is not yet delivery to the coordinator.
    fixture.drain(fixture.first);
    require(ctx, (fixture.acknowledgements[0] == 1u), "quiescence published exactly once after pressure");
    fixture.turns();
    require(ctx, (fixture.connections.empty() && ledger.released()), "retirement releases backing after acknowledgement");
    require(ctx, ((fixture.a.retired == 1u) && (fixture.b.retired == 1u) &&
        (fixture.acknowledgements[0] == 1u) && (fixture.acknowledgements[1] == 1u)), "single retirement and quiescence per endpoint");
    require(ctx, ((fixture.first.endpoint->notification_pins == 0u) && (fixture.second.endpoint->notification_pins == 0u)), "retirement releases both pins");
    if (std::strcmp(scenario, "retired") == 0)
    {
        fixture.stale(old, host::ELifecycle::install, page);
        fixture.stale(old, host::ELifecycle::activate, page);
        require(ctx, ((fixture.a.available == 1u) && (fixture.a.retired == 1u) && !fixture.a.query.token.value &&
            !fixture.a.query.active && !fixture.a.query.closing &&
            !fixture.first.preamble->work_pending()), "retired token stays absent");
    }
    if (std::strcmp(scenario, "successor") == 0)
    {
        ledger.count = 0u;
        fixture.a.request = true;
        fixture.first.preamble->process();
        fixture.drain(fixture.first);
        fixture.connections.progress(); // Offers only.
        fixture.first.preamble->process();
        fixture.second.preamble->process();
        require(ctx, ((fixture.a.offers == 2u) && (fixture.a.token.value != old.value)), "successor has distinct token");
        // The first empty preamble slot is reused, but its new accepted token
        // must not authorise reading an old install's descriptor.
        fixture.stale(old, host::ELifecycle::install, page);
        fixture.drain(fixture.first);
        fixture.drain(fixture.second);
        fixture.connections.progress(); // Installs only; ready has not arrived.
        fixture.first.preamble->process();
        fixture.second.preamble->process();
        fixture.stale(old, host::ELifecycle::activate, page);
        require(ctx, (fixture.a.available == 1u), "stale token cannot activate installed successor");
        fixture.drain(fixture.first);
        fixture.drain(fixture.second);
        fixture.turns();
        require(ctx, ((fixture.a.available == 2u) && (fixture.b.available == 2u) && (fixture.a.results == 2u) &&
            fixture.a.query.active && fixture.b.query.active && (fixture.a.query.token.value == fixture.a.token.value) &&
            (fixture.b.query.token.value == fixture.a.token.value)), "successor activates normally after stale controls");
        fixture.connections.close(fixture.first, fixture.a.token, connections::EStatus::cancelled);
        fixture.turns();
        require(ctx, (fixture.connections.empty() && ledger.released() && (fixture.a.retired == 2u) && (fixture.b.retired == 2u)), "successor retires normally");
    }
    fixture.stop();
}
}

int run_lifecycle_retention_tests(const char* const case_name)
{
#if MV_PLATFORM_WINDOWS
    (void)SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
#endif
    TTestContext ctx;
    if (std::strcmp(case_name, "guard-read") == 0)
    {
        SGuardPage page{ ctx };
        std::cerr << "LifecycleRetention guard-read armed" << std::endl;
        const volatile std::uint32_t* const pointer = static_cast<const volatile std::uint32_t*>(page.address);
        const std::uint32_t observed = *pointer;
        (void)observed;
        page.release(ctx);
        return 2; // A readable guard is a failed control, never a passing test.
    }
    const bool bulk = std::strncmp(case_name, "bulk-", 5u) == 0;
    const bool pod = std::strncmp(case_name, "pod-", 4u) == 0;
    const char* const scenario = case_name + (bulk ? 5u : (pod ? 4u : 0u));
    if ((!bulk && !pod) || ((std::strcmp(scenario, "deferred") != 0) && (std::strcmp(scenario, "closing") != 0) &&
        (std::strcmp(scenario, "retired") != 0) && (std::strcmp(scenario, "successor") != 0)))
    {
        std::cerr << "Unknown lifecycle-retention case: " << case_name << '\n';
        return 1;
    }
    SGuardPage page{ ctx };
    SAllocations ledger;
    memory::CMemoryAllocator allocator{ &ledger, &SAllocations::allocate, &SAllocations::free };
    memory::CMemoryContext memory{ allocator };
    {
        const tests::TMemoryContextScope scope{ &memory };
        run_case(ctx, memory, ledger, bulk, scenario, page);
    }
    require(ctx, memory.is_attribution_empty(), "all fixture storage released");
    require(ctx, (ledger.allocated == ledger.freed), "balanced fixture allocations");
    page.release(ctx);
    return ctx.report("LifecycleRetention");
}
