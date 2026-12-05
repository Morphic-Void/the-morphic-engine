
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    CommunicationFacade_test_cases.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    30 Nov 26
//
//  Authenticated communication, data pressure and bulk views through real preambles.

#include "tests/test_suites/CommunicationFacade_test_cases.hpp"
#include "tests/support/test_context.hpp"
#include "tests/support/test_scopes.hpp"
#include "tests/support/module_preamble_fixture.hpp"
#include "host/runtime/execution/direct_connections.hpp"
#include "host/runtime/host_restrictions.hpp"
#include "framework/communications/module_tests.hpp"
#include <cstring>

namespace
{
using tests::TTestContext;

void require(TTestContext& ctx, const bool condition, const char* const description)
{
    ctx.expect(condition, description, __LINE__, __FILE__);
    if (!condition)
    {
        std::cerr << "CommunicationFacade prerequisite: " << description << std::endl;
        std::_Exit(1);
    }
}

struct SAllocations
{
    struct SBlock { void* pointer{ nullptr }; bool released{ false }; };
    SBlock backing[64];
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
    bool retained(const unsigned limit) const noexcept
    {
        if (!limit || (limit > count))
        {
            return false;
        }
        for (unsigned index = 0u; index < limit; ++index)
        {
            if (backing[index].released) return false;
        }
        return true;
    }
    bool released(const unsigned limit) const noexcept
    {
        if (!limit || (limit > count))
        {
            return false;
        }
        for (unsigned index = 0u; index < limit; ++index)
        {
            if (!backing[index].released) return false;
        }
        return true;
    }
};


struct SConnection
{
    connections::SToken token;
    system_ids::id_type address{};
    services::SClientToken endpoint;
    module_ids::id_type module{};
    unsigned available{ 0u }, closing{ 0u }, retired{ 0u }, received{ 0u }, shaped{ 0u };
    bool allow_ack{ true }, acknowledged{ false };
};

struct SModule
{
    TTestContext* test{ nullptr };
    const modules::SExecutionContext* context{ nullptr };
    SConnection slots[2];
    unsigned count{ 0u }, participation{ 0u }, results{ 0u }, destroyed{ 0u }, host_messages{ 0u };
    modules::SExecutionNotification result;
    bool direct_input{ true }, stopping{ false };
    const void* action{ nullptr };
    void (*execute)(const void* const, const modules::CCommunication&){ nullptr };

    SConnection& slot(const connections::SToken token)
    {
        for (unsigned index = 0u; index < count; ++index)
        {
            if (slots[index].token.value == token.value)
            {
                return slots[index];
            }
        }
        require(*test, false, "known callback connection token");
        return slots[0];
    }
    void intent(const modules::SExecutionIntent& value)
    {
        require(*test, (context->communication->submit(value) == modules::ESubmission::accepted), "callback intent accepted");
    }
    void message(const modules::SInvocation& invocation)
    {
        require(*test, (invocation.message != nullptr), "message callback has payload");
        const connections::SSource& source = invocation.source;
        if (source.is_host())
        {
            require(*test, ((source.address == system_ids::host) && !source.endpoint.value && !source.connection.value), "Host source has no peer authority");
            require(*test, invocation.message->is_payload_a<services::OpenServiceResult>(), "expected Host message type");
            ++host_messages;
            return;
        }
        require(*test, (source.kind == connections::SSource::EKind::direct), "peer message retains direct source kind");
        SConnection& connection = slot(source.connection);
        require(*test, ((source.address == connection.address) && (source.endpoint.value == connection.endpoint.value)), "peer source preserves endpoint address and identity");
        if (invocation.message->is_payload_a<services::OpenServiceResult>())
        {
            ++connection.shaped;
            return;
        }
        modules::RunTestsResult value;
        require(*test, invocation.message->copy_payload_to(value), "direct payload type preserved");
        const unsigned sequence = connection.received;
        require(*test, ((invocation.message->query_async_slot() == static_cast<std::int32_t>(sequence)) &&
            (value.module == connection.module) && (value.status == modules::ETestRunStatus::success) &&
            (value.passed == sequence) && (value.failed == (sequence ^ 0x5a5au)) &&
            (value.skipped == (sequence + 17u))), "direct FIFO payload and correlation preserved");
        ++connection.received;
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
                self.intent(intent);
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
                require(*self.test, (self.count < 2u), "bounded connection fixture");
                SConnection& connection = self.slots[self.count++];
                connection.token = invocation->notification.connection;
                connection.address = invocation->notification.peer;
                connection.endpoint = invocation->notification.first;
                intent.kind = modules::SExecutionIntent::EKind::consent;
                intent.connection = connection.token;
                intent.decision = connections::EStatus::success;
                self.intent(intent);
                break;
            }
            case modules::EExecutionEvent::connection_available:
            {
                ++self.slot(invocation->notification.connection).available;
                break;
            }
            case modules::EExecutionEvent::connection_closing:
            {
                ++self.slot(invocation->notification.connection).closing;
                break;
            }
            case modules::EExecutionEvent::connection_retired:
            {
                ++self.slot(invocation->notification.connection).retired;
                break;
            }
            case modules::EExecutionEvent::connection_result:
            {
                require(*self.test, (invocation->notification.connection_status == connections::EStatus::success), "establishment succeeded");
                self.result = invocation->notification;
                ++self.results;
                break;
            }
            case modules::EExecutionEvent::message:
            {
                self.message(*invocation);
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
        if (self.execute)
        {
            const auto operation = self.execute;
            self.execute = nullptr;
            operation(self.action, *self.context->communication);
        }
        for (unsigned index = 0u; index < self.count; ++index)
        {
            SConnection& connection = self.slots[index];
            if (connection.closing && connection.allow_ack && !connection.acknowledged)
            {
                intent = {};
                intent.kind = modules::SExecutionIntent::EKind::connection_quiescent;
                intent.connection = connection.token;
                self.intent(intent);
                connection.acknowledged = true;
            }
        }
        *progress = {};
        progress->ready = 1u;
        progress->direct_input = self.direct_input ? 1u : 0u;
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
    SModule peers[3];
    host::SClientRecord clients[3]{
        { module_ids::executive, 961u, nullptr, { 1961u } },
        { module_ids::rendering, 962u, nullptr, { 1962u } },
        { module_ids::audio, 963u, nullptr, { 1963u } } };
    host::CHostRestrictions restrictions;
    modules::SRestrictionScope restriction;
    host::CDirectConnections connections;
    std::uint64_t ticks{ 0u };
    unsigned primary_blocks{ 0u };
    bool watch_primary{ false };

    static platform::threading::WaitError clock(void* const cookie, std::uint64_t& now) noexcept
    {
        now = ++*static_cast<std::uint64_t*>(cookie);
        return {};
    }
    SFixture(TTestContext& ctx, memory::CMemoryContext& memory, SAllocations& ledger)
        : test{ ctx }, allocations{ ledger }
    {
        require(test, (wake.initialise().code == platform::threading::EWaitError::none), "initialise fixture wake");
        //  Reuse the existing binding shim; connection state is entirely real.
        modules::SBoundModuleTestAccess::install(binding);
        require(test, restrictions.begin_invocation(clients[0].instance, true), "begin deadline restriction");
        const modules::SRestrictionEnterResult entered = restrictions.enter({ 0u });
        require(test, (entered.status == modules::ERestrictionStatus::success), "suspend establishment deadlines");
        restriction = entered.scope;
        for (unsigned index = 0u; index < 3u; ++index)
        {
            SModule& state = peers[index];
            host::SClientRecord& client = clients[index];
            state.test = &test;
            client.owner_wake = wake.endpoint();
            client.endpoint->owner_wake = wake.endpoint();
            client.endpoint->control_state.install_owner_wake(wake.endpoint());
            client.endpoint->identity = client.identity;
            client.endpoint->instance = client.instance;
            require(test, client.channel.emplace(*client.endpoint), "construct lifecycle channel");
            require(test, client.channel->initialise(memory, 32u, 32u), "initialise fixture channels");
            require(test, client.endpoint->worker_to_host_owned_msgs.initialise(0u), "initialise empty owner lane");
            modules::SExecutionV1 execution;
            execution.create = &SModule::create;
            execution.handle = &SModule::handle;
            execution.destroy = &SModule::destroy;
            require(test, client.preamble.emplace(*client.endpoint, *client.channel, binding, execution, memory,
                &state, platform::threading::SAwakeClock{ &ticks, &clock }), "construct real preamble");
            require(test, client.preamble->activate(), "activate pumped preamble");
        }
        turns();
        for (const SModule& state : peers) require(test, (state.participation == 1u), "preamble participated once");
    }
    system_ids::id_type address(const unsigned index) const
    {
        return system_ids::ops::make_system_id(clients[index].module, thread_ids::host);
    }
    host::SClientRecord* find(const system_ids::id_type value)
    {
        for (unsigned index = 0u; index < 3u; ++index)
        {
            if (address(index) == value) return &clients[index];
        }
        return nullptr;
    }
    void drain(host::SClientRecord& client)
    {
        host::SLifecycleMessage message;
        while (client.channel->read_host_control(message))
        {
            const connections::SToken token = message.notification.connection;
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
                    request.version = message.notification.connection_version;
                    request.bulk = message.notification.bulk;
                    request.pod_admission = message.notification.pod_admission;
                    host::SClientRecord* const first = find(request.first);
                    host::SClientRecord* const second = find(request.second);
                    require(test, (first && second), "known fixture destinations");
                    if (request.bulk.is_bulk()) request.bulk_peer = (first->module == client.module) ? second->module : first->module;
                    connections.request(client, first, second, request, message.correlation, restrictions.reader());
                    break;
                }
                case host::ELifecycle::decision:
                {
                    allocations.capture = true;
                    connections.decision(client, token, message.notification.connection_status);
                    allocations.capture = false;
                    break;
                }
                case host::ELifecycle::installed:
                {
                    connections.ready(client, token);
                    break;
                }
                case host::ELifecycle::activated:
                {
                    connections.activated(client, token);
                    break;
                }
                case host::ELifecycle::close:
                {
                    connections.close(client, token, message.notification.connection_status);
                    break;
                }
                case host::ELifecycle::quiescent:
                {
                    connections.quiescent(client, token);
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
    void turns(const unsigned count = 16u)
    {
        for (unsigned turn = 0u; turn < count; ++turn)
        {
            for (host::SClientRecord& client : clients) client.preamble->process();
            for (host::SClientRecord& client : clients)
            {
                drain(client);
                client.flush_controls();
            }
            connections.progress();
            if (watch_primary)
            {
                require(test, allocations.retained(primary_blocks), "held bulk backing survives closure");
                require(test, ((clients[0].endpoint->notification_pins == 2u) &&
                    (clients[1].endpoint->notification_pins == 1u)), "held bulk notification pins survive closure");
            }
        }
        for (const host::SClientRecord& client : clients) require(test, !client.preamble->failed(), "healthy preamble progression");
        require(test, !connections.failed(), "healthy coordinator progression");
    }
    template<typename TOperation>
    void invoke(const unsigned index, const TOperation& operation)
    {
        SModule& state = peers[index];
        state.action = &operation;
        state.execute = [](const void* const cookie, const modules::CCommunication& communication)
        {
            (*static_cast<const TOperation*>(cookie))(communication);
        };
        clients[index].preamble->process();
        require(test, !state.execute, "action executed inside authenticated callback");
        state.action = nullptr;
        require(test, !clients[index].preamble->failed(), "healthy facade action");
    }
    connections::SToken establish(const unsigned peer, const bool bulk = false, const unsigned producer = 0u)
    {
        const unsigned correlation = peers[0].results + 1u;
        invoke(0u, [&](const modules::CCommunication& communication)
        {
            modules::SExecutionIntent request;
            request.kind = modules::SExecutionIntent::EKind::connect;
            request.correlation = static_cast<std::int32_t>(correlation);
            request.first = address(0u);
            request.second = address(peer);
            if (bulk) request.bulk = { 129u, clients[producer].module };
            require(test, (communication.submit(request) == modules::ESubmission::accepted), "connection request accepted");
        });
        turns();
        const connections::SToken token = peers[0].result.connection;
        require(test, ((peers[0].results == correlation) && token.value &&
            (peers[0].result.correlation == static_cast<std::int32_t>(correlation))), "connection result correlated");
        for (const unsigned index : { 0u, peer })
        {
            const unsigned opposite = index ? 0u : peer;
            SConnection& slot = peers[index].slot(token);
            require(test, ((slot.available == 1u) && (slot.address == address(opposite)) &&
                (slot.endpoint.value == clients[opposite].identity.value)), "offer identifies actual peer");
            slot.module = clients[opposite].module;
            invoke(index, [&](const modules::CCommunication& communication)
            {
                const modules::SConnectionQuery query = communication.query({ modules::SDestination::EKind::connection, {}, token });
                require(test, (query.active && (query.token.value == token.value) && (query.peer == address(opposite))), "facade identifies active connection");
            });
        }
        return token;
    }
    void close(const unsigned source, const connections::SToken token)
    {
        invoke(source, [&](const modules::CCommunication& communication)
        {
            modules::SExecutionIntent request;
            request.kind = modules::SExecutionIntent::EKind::close_connection;
            request.connection = token;
            request.decision = connections::EStatus::cancelled;
            require(test, (communication.submit(request) == modules::ESubmission::accepted), "facade close accepted");
        });
        turns();
    }
    void stop()
    {
        connections.close_all();
        turns();
        require(test, connections.empty(), "all connections and results retired");
        for (host::SClientRecord& client : clients) client.preamble->request_stop(modules::EExecutionStop::requested);
        turns();
        for (unsigned index = 0u; index < 3u; ++index)
        {
            require(test, (clients[index].preamble->destroyed() && (peers[index].destroyed == 1u) &&
                !clients[index].endpoint->notification_pins), "runtime destroyed once after pins released");
            for (unsigned slot = 0u; slot < peers[index].count; ++slot)
            {
                require(test, ((peers[index].slots[slot].closing == 1u) && (peers[index].slots[slot].retired == 1u)), "each connection closes and retires once");
            }
        }
        require(test, allocations.released(allocations.count), "all transport backing released");
        require(test, (restrictions.leave(restriction) == modules::ERestrictionStatus::success), "release deadline restriction");
        require(test, restrictions.end_invocation(), "end deadline restriction");
    }
};

threading::CErasedPodMsg payload(const module_ids::id_type module, const unsigned sequence)
{
    return threading::make_pod_message(static_cast<std::int32_t>(sequence),
        modules::RunTestsResult{ module, modules::ETestRunStatus::success, sequence, (sequence ^ 0x5a5au), (sequence + 17u) });
}

void send(SFixture& fixture, const unsigned source, const modules::SDestination destination,
    const unsigned first, const unsigned count)
{
    fixture.invoke(source, [&](const modules::CCommunication& communication)
    {
        for (unsigned index = 0u; index < count; ++index)
        {
            require(fixture.test, (communication.submit(destination, payload(fixture.clients[source].module, first + index)) ==
                modules::ESubmission::accepted), "direct POD publication accepted");
        }
    });
}

void pod_exchange(SFixture& fixture, const bool pressure)
{
    const connections::SToken token = fixture.establish(1u);
    const modules::SDestination forward{ modules::SDestination::EKind::connection, {}, token };
    const modules::SDestination reverse{ modules::SDestination::EKind::peer, fixture.address(0u), token };
    if (!pressure)
    {
        send(fixture, 0u, forward, 0u, 12u);
        send(fixture, 1u, reverse, 0u, 12u);
        fixture.turns();
        require(fixture.test, ((fixture.peers[0].slot(token).received == 12u) &&
            (fixture.peers[1].slot(token).received == 12u)), "bidirectional POD delivery exactly once");
        return;
    }
    fixture.peers[1].direct_input = false;
    fixture.invoke(1u, [](const modules::CCommunication&) {});
    unsigned accepted = 0u;
    fixture.invoke(0u, [&](const modules::CCommunication& communication)
    {
        for (; accepted < 4096u; ++accepted)
        {
            const modules::ESubmission result = communication.submit(forward, payload(fixture.clients[0].module, accepted));
            if (result == modules::ESubmission::busy) break;
            require(fixture.test, (result == modules::ESubmission::accepted), "pressure accepts or reports busy");
        }
    });
    require(fixture.test, ((accepted != 0u) && (accepted < 4096u) &&
        (fixture.peers[1].slot(token).received == 0u)), "POD lane reaches real pressure before delivery");
    require(fixture.test, !fixture.clients[0].preamble->work_pending(), "full POD output does not spin");
    fixture.peers[1].direct_input = true;
    fixture.clients[1].preamble->process();
    require(fixture.test, (fixture.peers[1].slot(token).received != 0u), "peer consumes and frees POD capacity");
    require(fixture.test, fixture.clients[0].preamble->work_pending(), "POD output resumes when capacity returns");
    send(fixture, 0u, forward, accepted, 1u); // Retry precisely the unaccepted sequence.
    fixture.turns(128u);
    require(fixture.test, (fixture.peers[1].slot(token).received == (accepted + 1u)), "pressure recovery has no loss or duplicate");
    fixture.turns();
    require(fixture.test, (fixture.peers[1].slot(token).received == (accepted + 1u)), "drained POD lane stays empty");
}

void inactive_pod(SFixture& fixture, const unsigned source, const connections::SToken token, const bool retired)
{
    fixture.invoke(source, [&](const modules::CCommunication& communication)
    {
        const modules::SDestination destination{ modules::SDestination::EKind::connection, {}, token };
        const modules::SConnectionQuery query = communication.query(destination);
        require(fixture.test, (!query.active && (retired ? !query.token.value : (query.closing != 0u))), "closed POD query is inactive");
        require(fixture.test, (communication.submit(destination, payload(fixture.clients[source].module, 999u)) ==
            modules::ESubmission::no_pipe), "closed POD submission has no pipe");
    });
}

void pod_isolation(SFixture& fixture)
{
    const connections::SToken ab = fixture.establish(1u);
    const connections::SToken ac = fixture.establish(2u);
    fixture.invoke(1u, [&](const modules::CCommunication& communication)
    {
        require(fixture.test, (communication.submit({ modules::SDestination::EKind::connection, {}, ab },
            threading::make_pod_message(77, services::OpenServiceResult{})) == modules::ESubmission::accepted), "Host-shaped peer payload accepted as data");
    });
    fixture.turns();
    require(fixture.test, ((fixture.peers[0].slot(ab).shaped == 1u) &&
        (fixture.peers[0].host_messages == 0u)), "Host-shaped peer payload never gains Host authority");
    fixture.peers[0].direct_input = false;
    fixture.invoke(0u, [](const modules::CCommunication&) {});
    send(fixture, 1u, { modules::SDestination::EKind::connection, {}, ab }, 0u, 6u);
    send(fixture, 2u, { modules::SDestination::EKind::peer, fixture.address(0u), ac }, 0u, 6u);
    require(fixture.test, (fixture.clients[0].channel->to_module.post(threading::make_pod_message(77,
        services::OpenServiceResult{})) == host::EModulePipePost::published), "enqueue genuine Host source");
    fixture.clients[0].preamble->process();
    require(fixture.test, ((fixture.peers[0].host_messages == 1u) && (fixture.peers[0].slot(ab).received == 0u) &&
        (fixture.peers[0].slot(ac).received == 0u)), "paused direct input still services Host source");
    fixture.peers[0].direct_input = true;
    fixture.turns();
    require(fixture.test, ((fixture.peers[0].slot(ab).received == 6u) &&
        (fixture.peers[0].slot(ac).received == 6u)), "each direct source resumes its own FIFO");
    fixture.peers[0].direct_input = false;
    fixture.invoke(0u, [](const modules::CCommunication&) {});
    send(fixture, 1u, { modules::SDestination::EKind::connection, {}, ab }, 6u, 1u);
    fixture.peers[1].slot(ab).allow_ack = false;
    fixture.close(1u, ab);
    inactive_pod(fixture, 0u, ab, false);
    inactive_pod(fixture, 1u, ab, false);
    fixture.peers[0].direct_input = true;
    send(fixture, 2u, { modules::SDestination::EKind::connection, {}, ac }, 6u, 1u);
    send(fixture, 0u, { modules::SDestination::EKind::peer, fixture.address(2u), ac }, 0u, 1u);
    fixture.turns();
    require(fixture.test, ((fixture.peers[0].slot(ab).received == 6u) && (fixture.peers[0].slot(ac).received == 7u) &&
        (fixture.peers[2].slot(ac).received == 1u)), "closing one connection cancels its pending data and preserves sibling traffic");
    fixture.peers[1].slot(ab).allow_ack = true;
    fixture.turns();
    inactive_pod(fixture, 0u, ab, true);
    inactive_pod(fixture, 1u, ab, true);
    send(fixture, 2u, { modules::SDestination::EKind::connection, {}, ac }, 7u, 1u);
    fixture.turns();
    require(fixture.test, (fixture.peers[0].slot(ac).received == 8u), "sibling traffic survives peer retirement");
}

void bytes(TTestContext& test, const memory::CMemoryConstView view, const unsigned generation)
{
    require(test, (view && (view.bytes() == 129u)), "bulk facade exposes exact configured capacity");
    const unsigned char* const data = static_cast<const unsigned char*>(view.data());
    for (unsigned index = 0u; index < 129u; ++index)
    {
        require(test, (data[index] == static_cast<unsigned char>((generation + index) & 0xffu)), "bulk facade preserves published or held bytes");
    }
}

void bulk_case(SFixture& fixture, const unsigned producer)
{
    const unsigned consumer = 1u - producer;
    const connections::SToken token = fixture.establish(1u, true, producer);
    fixture.primary_blocks = fixture.allocations.count;
    const connections::SToken sibling = fixture.establish(2u);
    fixture.invoke(producer, [&](const modules::CCommunication& communication)
    {
        require(fixture.test, (!communication.consumer_data(token) && !communication.discard_and_acquire(token)), "producer cannot use consumer facade");
        require(fixture.test, (communication.submit({ modules::SDestination::EKind::connection, {}, token },
            payload(fixture.clients[producer].module, 0u)) == modules::ESubmission::no_pipe), "bulk connection is not a POD pipe");
    });
    fixture.invoke(consumer, [&](const modules::CCommunication& communication)
    {
        require(fixture.test, (!communication.producer_data(token) &&
            (communication.publish_bulk(token) == connections::EBulkPublish::inactive)), "consumer cannot use producer facade");
        require(fixture.test, (!communication.discard_and_acquire(token) && !communication.consumer_data(token)), "bulk facade exposes no unpublished data");
    });
    const auto publish = [&](const unsigned generation)
    {
        fixture.invoke(producer, [&](const modules::CCommunication& communication)
        {
            const memory::CMemoryView view = communication.producer_data(token);
            require(fixture.test, (view && (view.bytes() == 129u)), "producer receives configured writable view");
            unsigned char* const data = static_cast<unsigned char*>(view.data());
            for (unsigned index = 0u; index < 129u; ++index) data[index] = static_cast<unsigned char>((generation + index) & 0xffu);
            require(fixture.test, (communication.publish_bulk(token) == connections::EBulkPublish::published), "bulk facade publication succeeds");
        });
    };
    memory::CMemoryConstView held;
    publish(1u);
    fixture.invoke(consumer, [&](const modules::CCommunication& communication)
    {
        require(fixture.test, communication.discard_and_acquire(token), "consumer acquires published view");
        held = communication.consumer_data(token);
        bytes(fixture.test, held, 1u);
    });
    publish(2u);
    publish(3u);
    fixture.invoke(consumer, [&](const modules::CCommunication& communication)
    {
        bytes(fixture.test, held, 1u);
        held = memory::CMemoryConstView{};
        require(fixture.test, communication.discard_and_acquire(token), "consumer acquires latest publication");
        bytes(fixture.test, communication.consumer_data(token), 3u);
        require(fixture.test, (!communication.discard_and_acquire(token) && !communication.consumer_data(token)), "empty acquire releases the previous view");
    });
    publish(4u);
    fixture.invoke(consumer, [&](const modules::CCommunication& communication)
    {
        require(fixture.test, communication.discard_and_acquire(token), "consumer acquires view to retain through closure");
        held = communication.consumer_data(token);
    });
    fixture.peers[consumer].slot(token).allow_ack = false;
    fixture.watch_primary = true;
    fixture.close(producer, token);
    for (const unsigned index : { producer, consumer })
    {
        fixture.invoke(index, [&](const modules::CCommunication& communication)
        {
            require(fixture.test, (!communication.producer_data(token) && !communication.consumer_data(token) &&
                !communication.discard_and_acquire(token) && (communication.publish_bulk(token) == connections::EBulkPublish::inactive)), "closed bulk facade operations are inactive");
            const modules::SConnectionQuery query = communication.query({ modules::SDestination::EKind::connection, {}, token });
            require(fixture.test, (!query.active && query.closing), "closed bulk query is inactive");
        });
    }
    fixture.invoke(consumer, [&](const modules::CCommunication&) { bytes(fixture.test, held, 4u); });
    send(fixture, 0u, { modules::SDestination::EKind::connection, {}, sibling }, 0u, 1u);
    fixture.turns();
    require(fixture.test, (fixture.peers[2].slot(sibling).received == 1u), "POD sibling remains usable during bulk closure");
    held = memory::CMemoryConstView{};
    fixture.watch_primary = false;
    fixture.peers[consumer].slot(token).allow_ack = true;
    fixture.turns();
    require(fixture.test, fixture.allocations.released(fixture.primary_blocks), "bulk backing released after held view relinquished");
    for (const unsigned index : { producer, consumer })
    {
        fixture.invoke(index, [&](const modules::CCommunication& communication)
        {
            require(fixture.test, (!communication.producer_data(token) && !communication.consumer_data(token) &&
                !communication.discard_and_acquire(token) && (communication.publish_bulk(token) == connections::EBulkPublish::inactive) &&
                !communication.query({ modules::SDestination::EKind::connection, {}, token }).token.value), "retired bulk token stays absent");
        });
    }
    send(fixture, 0u, { modules::SDestination::EKind::peer, fixture.address(2u), sibling }, 1u, 1u);
    fixture.turns();
    require(fixture.test, (fixture.peers[2].slot(sibling).received == 2u), "POD sibling survives bulk retirement");
}
}

int run_communication_facade_tests(const char* const case_name)
{
    const bool exchange = std::strcmp(case_name, "pod-exchange") == 0;
    const bool pressure = std::strcmp(case_name, "pod-pressure") == 0;
    const bool isolation = std::strcmp(case_name, "pod-isolation") == 0;
    const bool first = std::strcmp(case_name, "bulk-first") == 0;
    const bool second = std::strcmp(case_name, "bulk-second") == 0;
    if (!exchange && !pressure && !isolation && !first && !second)
    {
        std::cerr << "Unknown communication-facade case: " << case_name << '\n';
        return 1;
    }
    TTestContext ctx;
    SAllocations ledger;
    memory::CMemoryAllocator allocator{ &ledger, &SAllocations::allocate, &SAllocations::free };
    memory::CMemoryContext memory{ allocator };
    {
        const tests::TMemoryContextScope scope{ &memory };
        SFixture fixture{ ctx, memory, ledger };
        if (exchange || pressure) pod_exchange(fixture, pressure);
        else if (isolation) pod_isolation(fixture);
        else bulk_case(fixture, first ? 0u : 1u);
        fixture.stop();
    }
    require(ctx, memory.is_attribution_empty(), "all fixture attribution released");
    require(ctx, (ledger.allocated == ledger.freed), "all fixture allocations balanced");
    return ctx.report("CommunicationFacade");
}
