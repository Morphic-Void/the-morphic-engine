
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    ConnectionEstablishment_test_cases.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    30 Nov 26
//
//  Real preambles exercise establishment failures and partial-installation cleanup.

#include "tests/test_suites/ConnectionEstablishment_test_cases.hpp"
#include "tests/support/test_context.hpp"
#include "tests/support/test_scopes.hpp"
#include "tests/support/module_preamble_fixture.hpp"
#include "host/runtime/execution/direct_connections.hpp"
#include "host/runtime/host_restrictions.hpp"
#include <cstring>

namespace
{
using tests::TTestContext;

void require(TTestContext& ctx, const bool condition, const char* const description)
{
    ctx.expect(condition, description, __LINE__, __FILE__);
    if (!condition)
    {
        std::cerr << "ConnectionEstablishment prerequisite: " << description << std::endl;
        std::_Exit(1);
    }
}

struct SAllocations
{
    struct SBlock { void* pointer{ nullptr }; bool released{ false }; };
    SBlock backing[64];
    int phase{ -1 }, fail_phase{ -1 };
    unsigned attempts[2]{}, fail_index{ 0u };
    bool failed{ false };
    unsigned count{ 0u }, allocated{ 0u }, freed{ 0u };
    bool capture{ false };
    static void* MV_STD_ABI_CALL allocate(void* const cookie, const std::size_t alignment,
        const std::size_t bytes) noexcept
    {
        SAllocations& self = *static_cast<SAllocations*>(cookie);
        if (self.phase >= 0)
        {
            const unsigned index = self.attempts[self.phase]++;
            if ((self.phase == self.fail_phase) && (index == self.fail_index))
            {
                self.failed = true;
                return nullptr;
            }
        }
        void* const pointer = tests::allocate_scalar_test_memory(nullptr, alignment, bytes);
        if (pointer)
        {
            ++self.allocated;
            if (self.capture)
            {
                if (self.count == 64u) std::_Exit(2);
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
                if ((self.backing[index].pointer == pointer) && !self.backing[index].released)
                {
                    self.backing[index].released = true;
                    break;
                }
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

struct SModule
{
    TTestContext* test{ nullptr };
    const modules::SExecutionContext* context{ nullptr };
    system_ids::id_type first{}, second{};
    connections::SToken token;
    modules::SConnectionQuery query;
    unsigned participation{ 0u }, offers{ 0u }, available{ 0u }, closing{ 0u }, retired{ 0u }, results{ 0u }, destroyed{ 0u };
    modules::SExecutionNotification result[8];
    connections::EStatus consent{ connections::EStatus::success };
    bool allow_consent{ true }, consent_sent{ false };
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
                self.consent_sent = false;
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
                require(*self.test, (self.results < 8u), "bounded result count");
                self.result[self.results++] = invocation->notification;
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
        if (self.token.value && self.allow_consent && !self.consent_sent && !self.closed)
        {
            intent.kind = modules::SExecutionIntent::EKind::consent;
            intent.connection = self.token;
            intent.decision = self.consent;
            self.submit(intent);
            self.consent_sent = true;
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
    SModule a, b, requester;
    bool deliver_requester{ true };
    host::SClientRecord first{ module_ids::executive, 951u, nullptr, { 1951u } };
    host::SClientRecord second{ module_ids::rendering, 952u, nullptr, { 1952u } };
    host::SClientRecord third{ module_ids::audio, 953u, nullptr, { 1953u } };
    host::CHostRestrictions restrictions;
    modules::SRestrictionScope restriction;
    host::CDirectConnections connections;
    std::uint64_t ticks{ 0u };
    unsigned acknowledgements[2]{}, installations[2]{}, activations[2]{};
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
        a.test = b.test = requester.test = &test;
        a.bulk = b.bulk = bulk;
        a.first = b.first = requester.first = system_ids::ops::make_system_id(first.module, thread_ids::host);
        a.second = b.second = requester.second = system_ids::ops::make_system_id(second.module, thread_ids::host);
        //  Suspend establishment deadlines through the public Host contract.
        //  These cases test lifecycle outcomes, not elapsed-time policy.
        require(test, restrictions.begin_invocation(first.instance, true), "begin deadline restriction");
        const modules::SRestrictionEnterResult entered = restrictions.enter({ 0u });
        require(test, (entered.status == modules::ERestrictionStatus::success), "suspend establishment deadlines");
        restriction = entered.scope;
        initialise(third, requester, memory);
        initialise(first, a, memory);
        initialise(second, b, memory);
        turns();
        require(test, ((a.participation == 1u) && (b.participation == 1u) && (requester.participation == 1u)), "both preambles participated");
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
                    allocations.phase = 0;
                    connections.request(client, &first, &second, request, message.correlation, restrictions.reader());
                    allocations.phase = -1;
                    break;
                }
                case host::ELifecycle::decision:
                {
                    allocations.capture = true;
                    allocations.phase = 1;
                    connections.decision(client, message.notification.connection, message.notification.connection_status);
                    allocations.capture = false;
                    allocations.phase = -1;
                    break;
                }
                case host::ELifecycle::installed:
                {
                    ++installations[(&client == &first) ? 0u : 1u];
                    connections.ready(client, message.notification.connection);
                    break;
                }
                case host::ELifecycle::activated:
                {
                    ++activations[(&client == &first) ? 0u : 1u];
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
                    if (message.operation == host::ELifecycle::seal) connections.close_client(client);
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
    void progress()
    {
        first.flush_controls();
        second.flush_controls();
        third.flush_controls();
        connections.progress();
    }
    void turns()
    {
        for (unsigned turn = 0u; turn < 16u; ++turn)
        {
            first.preamble->process();
            second.preamble->process();
            if (deliver_requester) third.preamble->process();
            drain(first);
            drain(second);
            drain(third);
            progress();
            if ((allocations.count != 0u) && !allocations.failed &&
                ((acknowledgements[0] < a.offers) || (acknowledgements[1] < b.offers)))
            {
                retained();
            }
        }
        require(test, (!first.preamble->failed() && !second.preamble->failed() &&
            !third.preamble->failed() && !connections.failed()), "healthy lifecycle progression");
    }
    void retained()
    {
        require(test, (!connections.empty() && allocations.live()), "backing retained until delivered quiescence");
        require(test, ((first.endpoint->notification_pins == 1u) && (second.endpoint->notification_pins == 1u)), "pins retained until delivered quiescence");
    }
    void released()
    {
        require(test, ((allocations.count == 0u) || allocations.released()), "all partial transport allocations released");
        require(test, ((first.endpoint->notification_pins == 0u) && (second.endpoint->notification_pins == 0u)), "both notification pins released");
    }
    void no_availability()
    {
        require(test, ((a.available == 0u) && (b.available == 0u) && !a.query.active && !b.query.active &&
            (activations[0] == 0u) && (activations[1] == 0u)), "incomplete establishment never activates");
    }
    void check_result(const SModule& module, const unsigned index, const connections::EStatus status,
        const connections::SToken token)
    {
        require(test, (module.results == (index + 1u)), "exactly one correlated result per request");
        const modules::SExecutionNotification& result = module.result[index];
        require(test, (result.connection_status == status), "result preserves expected status");
        require(test, ((result.correlation == static_cast<std::int32_t>(index + 1u)) &&
            (result.connection.value == token.value) && (result.first.value == first.identity.value) &&
            (result.second.value == second.identity.value)), "result preserves correlation token and participant identities");
    }
    void offer(SModule& source, host::SClientRecord& client)
    {
        source.request = true;
        client.preamble->process();
        drain(client);
        progress();
        first.preamble->process();
        second.preamble->process();
        require(test, ((a.offers == 1u) && (b.offers == 1u) && a.token.value &&
            (a.token.value == b.token.value)), "both real preambles received one offer");
    }
    std::uint32_t fill(host::SClientRecord& client)
    {
        host::SLifecycleMessage padding;
        padding.operation = host::ELifecycle::stop;
        padding.correlation = k_padding;
        const std::uint32_t count = client.channel->lifecycle.to_preamble.writable_count();
        require(test, (count != 0u), "pressure lane initially has capacity");
        for (std::uint32_t index = 0u; index < count; ++index)
        {
            require(test, client.channel->host_control(padding), "fill result or install lane");
        }
        require(test, !client.channel->host_control(padding), "pressure lane really full");
        return count;
    }
    void unfill(host::SClientRecord& client, const std::uint32_t count)
    {
        //  The driver temporarily owns the sole consumer role while this
        //  preamble is paused. Padding never reaches production dispatch.
        for (std::uint32_t index = 0u; index < count; ++index)
        {
            host::SLifecycleMessage message;
            require(test, (client.channel->read_preamble_control(message) &&
                (message.correlation == k_padding) && (message.operation == host::ELifecycle::stop)), "discard only pressure padding");
        }
    }
    void recover(SModule& source)
    {
        const unsigned previous = source.results;
        const unsigned available = a.available;
        const connections::SToken old = a.token;
        allocations.count = 0u;
        allocations.failed = false;
        allocations.fail_phase = -1;
        a.consent = b.consent = connections::EStatus::success;
        a.allow_consent = b.allow_consent = true;
        a.allow_ack = b.allow_ack = true;
        source.request = true;
        turns();
        require(test, ((a.available == (available + 1u)) && (b.available == a.available) &&
            a.query.active && b.query.active && (a.token.value != old.value)), "fresh request succeeds after cleanup");
        check_result(source, previous, connections::EStatus::success, a.token);
        connections.close(first, a.token, connections::EStatus::cancelled);
        turns();
        require(test, connections.empty(), "recovery request fully retired");
        released();
    }
    void stop()
    {
        third.preamble->request_stop(modules::EExecutionStop::requested);
        first.preamble->request_stop(modules::EExecutionStop::requested);
        second.preamble->request_stop(modules::EExecutionStop::requested);
        turns();
        require(test, (third.preamble->destroyed() && (requester.destroyed == 1u)), "requester runtime destroyed once");
        require(test, (restrictions.leave(restriction) == modules::ERestrictionStatus::success), "release deadline restriction");
        require(test, restrictions.end_invocation(), "end deadline restriction");
        require(test, (first.preamble->destroyed() && second.preamble->destroyed() && (a.destroyed == 1u) && (b.destroyed == 1u)), "both pumped runtimes destroyed once");
    }
};

void consent_case(SFixture& fixture, const bool reverse, const bool unsupported)
{
    SModule& refusing = reverse ? fixture.b : fixture.a;
    SModule& accepting = reverse ? fixture.a : fixture.b;
    host::SClientRecord& accepted_client = reverse ? fixture.first : fixture.second;
    refusing.allow_consent = false;
    refusing.consent = unsupported ? connections::EStatus::unsupported : connections::EStatus::rejected;
    fixture.offer(fixture.a, fixture.first);
    fixture.drain(accepted_client);
    fixture.progress();
    fixture.turns();
    fixture.no_availability();
    require(fixture.test, (accepting.consent_sent && !refusing.consent_sent &&
        (fixture.a.results == 0u) && (fixture.allocations.count == 0u)), "one consent alone cannot install or report success");
    refusing.allow_consent = true;
    fixture.turns();
    fixture.no_availability();
    fixture.check_result(fixture.a, 0u, refusing.consent, fixture.a.token);
    require(fixture.test, (fixture.connections.empty() && (fixture.a.closing == 1u) &&
        (fixture.b.closing == 1u) && (fixture.a.retired == 1u) && (fixture.b.retired == 1u) &&
        (fixture.allocations.count == 0u)), "refusal cleans both offers without transport allocation");
    fixture.released();
    fixture.recover(fixture.a);
}

void partial_case(SFixture& fixture, const bool reverse, const bool queued)
{
    host::SClientRecord& delayed = reverse ? fixture.second : fixture.first;
    host::SClientRecord& installed = reverse ? fixture.first : fixture.second;
    SModule& held = reverse ? fixture.a : fixture.b;
    const unsigned delayed_index = reverse ? 1u : 0u;
    const unsigned installed_index = reverse ? 0u : 1u;
    held.allow_ack = false;
    fixture.offer(fixture.a, fixture.first);
    const std::uint32_t padding = queued ? 0u : fixture.fill(delayed);
    fixture.drain(fixture.first);
    fixture.drain(fixture.second);
    fixture.progress();
    installed.preamble->process();
    fixture.drain(installed);
    fixture.progress();
    require(fixture.test, ((fixture.installations[installed_index] == 1u) &&
        (fixture.installations[delayed_index] == 0u)), "exactly one installation acknowledged");
    fixture.no_availability();
    fixture.retained();
    if (queued) delayed.preamble->request_stop(modules::EExecutionStop::requested);
    fixture.connections.close(delayed, fixture.a.token, connections::EStatus::cancelled);
    if (!queued) fixture.unfill(delayed, padding);
    fixture.turns();
    fixture.no_availability();
    require(fixture.test, (fixture.installations[delayed_index] == 0u), "late or unpublished installation cannot override cancellation");
    fixture.check_result(fixture.a, 0u, connections::EStatus::cancelled, fixture.a.token);
    require(fixture.test, ((fixture.a.closing == 1u) && (fixture.b.closing == 1u) &&
        (fixture.acknowledgements[delayed_index] == 1u) && (fixture.acknowledgements[installed_index] == 0u) &&
        (fixture.a.retired == 0u) && (fixture.b.retired == 0u) && (fixture.a.destroyed == 0u) && (fixture.b.destroyed == 0u)), "partial install waits for installed peer to relinquish");
    fixture.retained();
    held.allow_ack = true;
    fixture.turns();
    require(fixture.test, (fixture.connections.empty() && (fixture.a.retired == 1u) &&
        (fixture.b.retired == 1u) && (fixture.acknowledgements[0] == 1u) &&
        (fixture.acknowledgements[1] == 1u)), "partial installation retires exactly once after both acknowledgements");
    fixture.released();
    if (!queued) fixture.recover(fixture.a);
}

void result_case(SFixture& fixture, const bool failure)
{
    fixture.offer(fixture.requester, fixture.third);
    fixture.deliver_requester = false;
    const std::uint32_t padding = fixture.fill(fixture.third);
    fixture.drain(fixture.first);
    fixture.drain(fixture.second);
    fixture.progress();
    if (failure) fixture.connections.close(fixture.first, fixture.a.token, connections::EStatus::cancelled);
    fixture.turns();
    if (failure) fixture.no_availability();
    else
    {
        require(fixture.test, ((fixture.a.available == 1u) && (fixture.b.available == 1u)), "successful result ready before retirement");
        fixture.connections.close(fixture.first, fixture.a.token, connections::EStatus::cancelled);
        fixture.turns();
    }
    require(fixture.test, ((fixture.a.retired == 1u) && (fixture.b.retired == 1u) &&
        fixture.connections.client_idle(fixture.first) && fixture.connections.client_idle(fixture.second)), "both participants retired independently of result pressure");
    fixture.released();
    require(fixture.test, ((fixture.requester.results == 0u) && !fixture.connections.empty() &&
        !fixture.connections.client_idle(fixture.third)), "result obligation survives transport retirement");
    fixture.unfill(fixture.third, padding);
    fixture.progress();
    require(fixture.test, (fixture.third.channel->lifecycle.to_preamble.readable_count() == 1u), "one retained result published when capacity returns");
    fixture.deliver_requester = true;
    fixture.turns();
    fixture.check_result(fixture.requester, 0u, (failure ? connections::EStatus::cancelled : connections::EStatus::success), fixture.a.token);
    require(fixture.test, (fixture.connections.empty() && fixture.connections.client_idle(fixture.third)), "delivered result releases requester obligation");
    fixture.turns();
    require(fixture.test, (fixture.requester.results == 1u), "retained result delivered once after repeated progress");
    fixture.recover(fixture.requester);
}

template<typename TOperation>
void with_fixture(TTestContext& ctx, const bool bulk, const TOperation& operation)
{
    SAllocations ledger;
    memory::CMemoryAllocator allocator{ &ledger, &SAllocations::allocate, &SAllocations::free };
    memory::CMemoryContext memory{ allocator };
    {
        const tests::TMemoryContextScope scope{ &memory };
        SFixture fixture{ ctx, memory, ledger, bulk };
        operation(fixture);
        fixture.stop();
    }
    require(ctx, memory.is_attribution_empty(), "all fixture storage released");
    require(ctx, (ledger.allocated == ledger.freed), "balanced fixture allocations");
}

void allocation_cases(TTestContext& ctx, const bool bulk)
{
    unsigned attempts[2]{};
    with_fixture(ctx, bulk, [&](SFixture& fixture)
    {
        fixture.a.request = true;
        fixture.turns();
        fixture.check_result(fixture.a, 0u, connections::EStatus::success, fixture.a.token);
        attempts[0] = fixture.allocations.attempts[0];
        attempts[1] = fixture.allocations.attempts[1];
        require(ctx, ((attempts[0] != 0u) && (attempts[1] >= (bulk ? 1u : 2u))), "allocation baseline covers record and transport setup");
        fixture.connections.close(fixture.first, fixture.a.token, connections::EStatus::cancelled);
        fixture.turns();
        fixture.released();
    });
    for (int phase = 0; phase < 2; ++phase)
    {
        for (unsigned index = 0u; index < attempts[phase]; ++index)
        {
            with_fixture(ctx, bulk, [&](SFixture& fixture)
            {
                fixture.allocations.fail_phase = phase;
                fixture.allocations.fail_index = index;
                fixture.a.request = true;
                fixture.turns();
                require(ctx, fixture.allocations.failed, "selected allocation failure was reached");
                require(ctx, (fixture.allocations.attempts[phase] == (index + 1u)), "setup stops at failed allocation");
                fixture.no_availability();
                fixture.check_result(fixture.a, 0u, connections::EStatus::allocation_failed, fixture.a.token);
                require(ctx, fixture.connections.empty(), "failed allocation leaves no coordinator obligation");
                require(ctx, ((phase != 0) || ((fixture.a.offers == 0u) && (fixture.b.offers == 0u))), "record allocation refusal publishes no offer");
                require(ctx, ((phase != 1) || ((fixture.a.retired == 1u) && (fixture.b.retired == 1u))), "transport allocation failure retires both offers");
                fixture.released();
                fixture.recover(fixture.a);
            });
        }
    }
}
}

int run_connection_establishment_tests(const char* const case_name)
{
    TTestContext ctx;
    const bool bulk = std::strncmp(case_name, "bulk-", 5u) == 0;
    const bool pod = std::strncmp(case_name, "pod-", 4u) == 0;
    const char* const scenario = case_name + (bulk ? 5u : (pod ? 4u : 0u));
    const bool rejection = (std::strcmp(scenario, "reject-first") == 0) || (std::strcmp(scenario, "reject-second") == 0);
    const bool unsupported = (std::strcmp(scenario, "unsupported-first") == 0) || (std::strcmp(scenario, "unsupported-second") == 0);
    const bool queued = (std::strcmp(scenario, "queued-first") == 0) || (std::strcmp(scenario, "queued-second") == 0);
    const bool blocked = (std::strcmp(scenario, "blocked-first") == 0) || (std::strcmp(scenario, "blocked-second") == 0);
    const bool result = pod && ((std::strcmp(scenario, "result-success") == 0) || (std::strcmp(scenario, "result-failure") == 0));
    const bool allocation = std::strcmp(scenario, "allocation") == 0;
    if ((!bulk && !pod) || (!rejection && !unsupported && !queued && !blocked && !result && !allocation))
    {
        std::cerr << "Unknown connection-establishment case: " << case_name << '\n';
        return 1;
    }
    const bool reverse = std::strstr(scenario, "second") != nullptr;
    if (allocation) allocation_cases(ctx, bulk);
    else
    {
        with_fixture(ctx, bulk, [&](SFixture& fixture)
        {
            if (rejection || unsupported) consent_case(fixture, reverse, unsupported);
            else if (queued || blocked) partial_case(fixture, reverse, queued);
            else result_case(fixture, std::strcmp(scenario, "result-failure") == 0);
        });
        //  A stopped endpoint cannot be reopened. Recreate the endpoints for
        //  the recovery control after the old fixture has fully released memory.
        if (queued)
        {
            with_fixture(ctx, bulk, [](SFixture& fixture) { fixture.recover(fixture.a); });
        }
    }
    return ctx.report("ConnectionEstablishment");
}
