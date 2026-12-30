
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    ConnectionRequests_test_cases.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    30 Nov 26
//
//  Negotiation, request ownership and endpoint replacement through real preambles.

#include "tests/test_suites/ConnectionRequests_test_cases.hpp"
#include "tests/support/test_context.hpp"
#include "tests/support/test_scopes.hpp"
#include "tests/support/module_preamble_fixture.hpp"
#include "tests/environment/local_type_ids.hpp"
#include "host/runtime/execution/direct_connections.hpp"
#include "host/runtime/host_restrictions.hpp"
#include "framework/communications/module_tests.hpp"
#include <cstring>

namespace connection_request_types
{
struct SUnknownLocal { std::uint32_t value; };

struct SUnknownSystem { std::uint32_t value; };
}
MV_REGISTER_LOCAL_TYPE(connection_request_types::SUnknownLocal,
    local_type_ids::ops::encode_id(local_type_ids::ops::encode_index(1234u)));
// morphic-policy: suppress-next-line GID002 reason="structural admission test requires an unregistered system identity"
MV_REGISTER_SYSTEM_TYPE(connection_request_types::SUnknownSystem,
    system_type_ids::ops::encode_id(system_type_ids::ops::encode_index(system_type_ids::k_count)));

namespace
{
using tests::TTestContext;

void require(TTestContext& ctx, const bool condition, const char* const description)
{
    ctx.expect(condition, description, __LINE__, __FILE__);
    if (!condition)
    {
        std::cerr << "ConnectionRequests prerequisite: " << description << std::endl;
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
    connections::EPodAdmission mode{};
    type_id unsupported[2]{};
    unsigned rejected{}, local{};
    unsigned available{ 0u }, closing{ 0u }, retired{ 0u }, received{ 0u }, shaped{ 0u };
    bool allow_ack{ true }, acknowledged{ false }, consent_sent{ false };
};

struct SModule
{
    TTestContext* test{ nullptr };
    const modules::SExecutionContext* context{ nullptr };
    SConnection slots[8];
    unsigned count{ 0u }, participation{ 0u }, results{ 0u }, destroyed{ 0u }, host_messages{ 0u };
    modules::SExecutionNotification result[128];
    bool participate_on_start{ true }, allow_consent{ false };
    connections::EStatus decision{ connections::EStatus::success };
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
        if (invocation.message->is_payload_a<test_environment::STestAssetSaveState>())
        {
            ++connection.local;
            return;
        }
        if (invocation.message->is_payload_a<services::OpenServiceResult>())
        {
            ++connection.shaped;
            return;
        }
        modules::RunTestsResult value;
        if ((connection.mode == connections::EPodAdmission::same_module_structural) && !invocation.message->is_payload_a<modules::RunTestsResult>())
        {
            require(*test, (connection.rejected < 2u), "bounded unsupported-message journal");
            connection.unsupported[connection.rejected++] = invocation.message->query_message_type_id();
            return;
        }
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
                if (self.participate_on_start) self.intent(intent);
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
                require(*self.test, (self.count < 8u), "bounded connection fixture");
                SConnection& connection = self.slots[self.count++];
                connection.token = invocation->notification.connection;
                connection.address = invocation->notification.peer;
                connection.endpoint = invocation->notification.first;
                connection.mode = invocation->notification.pod_admission;
                break;
            }
            case modules::EExecutionEvent::connection_available:
            {
                SConnection& connection = self.slot(invocation->notification.connection);
                require(*self.test, (connection.mode == invocation->notification.pod_admission), "activated mode matches offer");
                ++connection.available;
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
                require(*self.test, (self.results < 128u), "bounded result journal");
                const modules::SExecutionNotification& result = invocation->notification;
                if ((result.connection_status == connections::EStatus::success) ||
                    (result.connection_status == connections::EStatus::already_connected))
                {
                    for (unsigned index = 0u; index < self.count; ++index)
                    {
                        if (self.slots[index].token.value == result.connection.value)
                        {
                            require(*self.test, (self.slots[index].available == 1u), "participant availability precedes success");
                        }
                    }
                }
                self.result[self.results++] = result;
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
            if (self.allow_consent && !connection.consent_sent && !connection.closing)
            {
                intent = {};
                intent.kind = modules::SExecutionIntent::EKind::consent;
                intent.connection = connection.token;
                intent.decision = self.decision;
                self.intent(intent);
                connection.consent_sent = true;
            }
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
    memory::CMemoryContext& memory;
    SAllocations& allocations;
    platform::threading::COwnerWait wake;
    modules::CBoundModule binding;
    SModule peers[4];
    threading::CEndpointResources sibling{ module_ids::executable, module_ids::executive, thread_ids::executive };
    threading::CEndpointResources successor{ module_ids::executable, module_ids::executive, thread_ids::executive };
    host::SClientRecord clients[4];
    bool running[4]{}, mapped[4]{};
    modules::SExecutionNotification wire[4][128];
    unsigned publications[4]{}, submissions[4]{};
    host::CHostRestrictions restrictions;
    modules::SRestrictionScope restriction;
    host::CDirectConnections connections;
    std::uint64_t ticks{ 0u };
    unsigned hold_request{ 4u }, held_source{ 4u };
    host::SLifecycleMessage held;
    enum class EInstallFault { none, changed_mode, failed_wake };
    EInstallFault install_fault{};
    host::SDirectEndpointDescriptor altered;
    platform::threading::COwnerWait failed_native;
    threading::CWaitPredicate epoch;
    threading::CNotification failed_wake;
    unsigned watch_begin{ 0u }, watch_end{ 0u }, watch_pins[4]{};
    bool watching{ false };

    static platform::threading::WaitError clock(void* const cookie, std::uint64_t& now) noexcept
    {
        now = ++*static_cast<std::uint64_t*>(cookie);
        return {};
    }
    SFixture(TTestContext& ctx, memory::CMemoryContext& context, SAllocations& ledger,
        const bool delay_participation = false, const bool siblings = false, const bool distinct_instance = false)
        : test{ ctx }, memory{ context }, allocations{ ledger },
          clients{ { module_ids::executive, 971u, nullptr, { 1971u } },
              { (siblings ? module_ids::executive : module_ids::rendering), 972u, nullptr, { ((siblings && !distinct_instance) ? 1971u : 1972u) } },
              { module_ids::audio, 973u, nullptr, { 1973u } },
              { (siblings ? module_ids::executive : module_ids::rendering), 974u, nullptr, { (siblings ? 1971u : 1974u) } } }
    {
        if (siblings)
        {
            clients[1].endpoint = &sibling;
            clients[3].endpoint = &successor;
        }
        require(test, (wake.initialise().code == platform::threading::EWaitError::none), "initialise fixture wake");
        modules::SBoundModuleTestAccess::install(binding);
        require(test, restrictions.begin_invocation(clients[0].instance, true), "begin deadline restriction");
        const modules::SRestrictionEnterResult entered = restrictions.enter({ 0u });
        require(test, (entered.status == modules::ERestrictionStatus::success), "suspend establishment deadlines");
        restriction = entered.scope;
        peers[1].participate_on_start = !delay_participation;
        for (unsigned index = 0u; index < 3u; ++index) start(index);
        turns();
        require(test, ((peers[0].participation == 1u) && (peers[2].participation == 1u) &&
            (peers[1].participation == (delay_participation ? 0u : 1u))), "only requested participants register");
    }
    void start(const unsigned index)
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
        running[index] = mapped[index] = true;
    }
    system_ids::id_type address(const unsigned index) const
    {
        return system_ids::ops::make_system_id(clients[index].module, clients[index].endpoint->thread_id);
    }
    host::SClientRecord* find(const system_ids::id_type value)
    {
        for (unsigned index = 0u; index < 4u; ++index)
        {
            if (mapped[index] && (address(index) == value))
            {
                return &clients[index];
            }
        }
        return nullptr;
    }
    void process(const unsigned index)
    {
        // One thread temporarily takes the sole reader role, then restores the
        // exact bounded batch. Require full consumption before observing again.
        host::CModuleChannel& channel = *clients[index].channel;
        host::SLifecycleMessage messages[32];
        unsigned count = 0u;
        while (count < 32u)
        {
            if (!channel.read_preamble_control(messages[count])) break;
            if ((index == 0u) && (messages[count].operation == host::ELifecycle::install) && (install_fault != EInstallFault::none))
            {
                altered = *messages[count].descriptor;
                if (install_fault == EInstallFault::changed_mode)
                {
                    altered.pod_admission = connections::EPodAdmission::registered_system;
                }
                else
                {
                    require(test, (failed_native.initialise().code == platform::threading::EWaitError::none), "prepare peer wake");
                    require(test, epoch.acquire_control(), "prepare peer epoch");
                    successor.native_wait = &failed_native;
                    successor.owner_wake = wake.endpoint();
                    require(test, failed_wake.initialise(successor.worker_wake(epoch)), "install controlled failing wake target");
                    failed_native.record_failure({ platform::threading::EOwnerWaitDomain::none,
                        platform::threading::EOwnerWaitOperation::signal, 1u });
                    altered.peer_notification = failed_wake.endpoint();
                }
                messages[count].descriptor = &altered;
            }
            if (messages[count].operation == host::ELifecycle::connection_result)
            {
                require(test, (publications[index] < 128u), "bounded publication journal");
                modules::SExecutionNotification& result = wire[index][publications[index]++];
                result = messages[count].notification;
                result.correlation = messages[count].correlation;
            }
            ++count;
        }
        require(test, !channel.lifecycle.to_preamble.readable_count(), "inspection covers complete control batch");
        for (unsigned item = 0u; item < count; ++item)
        {
            require(test, channel.host_control(messages[item]), "restore observed control exactly once");
        }
        clients[index].preamble->process();
        require(test, !channel.lifecycle.to_preamble.readable_count(), "observed batch consumed before next inspection");
        if (clients[index].preamble->failed())
        {
            const threading::EEndpointFailure reason = clients[index].endpoint->failure.load();
            require(test, ((index == 0u) && (((install_fault == EInstallFault::changed_mode) && (reason == threading::EEndpointFailure::lifecycle_failure)) ||
                ((install_fault == EInstallFault::failed_wake) && (reason == threading::EEndpointFailure::wake_failed)))),
                "only the injected endpoint failure is allowed");
        }
    }
    void route(const unsigned index, const host::SLifecycleMessage& message)
    {
        host::SClientRecord& client = clients[index];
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
                if (request.bulk.is_bulk() && first && second)
                {
                    request.bulk_peer = (first->module == client.module) ? second->module : first->module;
                }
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
    void turns(const unsigned count = 16u)
    {
        for (unsigned turn = 0u; turn < count; ++turn)
        {
            for (unsigned index = 0u; index < 4u; ++index)
            {
                if (running[index]) process(index);
            }
            for (unsigned index = 0u; index < 4u; ++index)
            {
                if (!running[index]) continue;
                host::SLifecycleMessage message;
                while (clients[index].channel->read_host_control(message))
                {
                    if ((index == hold_request) && (message.operation == host::ELifecycle::connect))
                    {
                        require(test, (held_source == 4u), "only one delayed request");
                        held = message;
                        held_source = index;
                        hold_request = 4u;
                    }
                    else route(index, message);
                }
                clients[index].flush_controls();
            }
            connections.progress();
            require(test, !connections.failed(), "healthy coordinator progression");
            if (watching)
            {
                require(test, (watch_end > watch_begin), "watched transport owns backing");
                for (unsigned block = watch_begin; block < watch_end; ++block)
                {
                    require(test, !allocations.backing[block].released, "stale quiescence cannot release successor backing");
                }
                for (unsigned index = 0u; index < 4u; ++index)
                {
                    require(test, (clients[index].endpoint->notification_pins == watch_pins[index]), "stale authority cannot release successor pins");
                }
            }
        }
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
        process(index);
        require(test, !state.execute, "action executed inside authenticated callback");
        state.action = nullptr;
    }
    modules::SExecutionIntent request(const unsigned source, const unsigned first, const unsigned second,
        const std::int32_t correlation, const connections::SBulkConfiguration bulk = {}, const std::uint32_t version = 1u,
        const modules::ESubmission expected = modules::ESubmission::accepted,
        const connections::EPodAdmission mode = connections::EPodAdmission::registered_system)
    {
        modules::SExecutionIntent intent;
        intent.kind = modules::SExecutionIntent::EKind::connect;
        intent.first = address(first);
        intent.second = address(second);
        intent.correlation = correlation;
        intent.bulk = bulk;
        intent.connection_version = version;
        intent.pod_admission = mode;
        invoke(source, [&](const modules::CCommunication& communication)
        {
            require(test, (communication.submit(intent) == expected), "request has expected synchronous outcome");
        });
        if (expected == modules::ESubmission::accepted) ++submissions[source];
        return intent;
    }
    void totals(const unsigned index, const unsigned count)
    {
        require(test, (publications[index] == count), "exactly one result publication per accepted request");
        require(test, (peers[index].results == count), "exactly one result callback per accepted request");
    }
    void result(const unsigned index, const unsigned ordinal, const std::int32_t correlation,
        const connections::EStatus status, const connections::SToken token, const unsigned first, const unsigned second)
    {
        require(test, ((ordinal < publications[index]) && (ordinal < peers[index].results)), "expected result exists");
        for (const modules::SExecutionNotification* const value : { &wire[index][ordinal], &peers[index].result[ordinal] })
        {
            require(test, ((value->correlation == correlation) && (value->connection_status == status) &&
                (value->connection.value == token.value)), "result preserves correlation status and token");
            const std::uint64_t first_id = mapped[first] ? clients[first].identity.value : 0u;
            const std::uint64_t second_id = mapped[second] ? clients[second].identity.value : 0u;
            require(test, ((value->first.value == first_id) && (value->second.value == second_id)), "result preserves ordered endpoint identities");
        }
    }
    void active(const unsigned first, const unsigned second, const connections::SToken token)
    {
        for (const unsigned index : { first, second })
        {
            const unsigned opposite = (index == first) ? second : first;
            SConnection& slot = peers[index].slot(token);
            require(test, ((slot.available == 1u) && (slot.address == address(opposite)) &&
                (slot.endpoint.value == clients[opposite].identity.value)), "one activation identifies exact peer");
            slot.module = clients[opposite].module;
            invoke(index, [&](const modules::CCommunication& communication)
            {
                const modules::SConnectionQuery query = communication.query({ modules::SDestination::EKind::connection, {}, token });
                require(test, (query.active && (query.token.value == token.value) && (query.peer == address(opposite))), "expected connection remains active");
            });
        }
    }
    connections::SToken establish(const unsigned second, const std::int32_t correlation,
        const connections::SBulkConfiguration bulk = {})
    {
        const unsigned before = peers[0].results;
        peers[0].allow_consent = peers[second].allow_consent = true;
        request(0u, 0u, second, correlation, bulk);
        turns();
        totals(0u, (before + 1u));
        const connections::SToken token = peers[0].result[before].connection;
        require(test, (token.value != 0u), "successful request has a token");
        result(0u, before, correlation, connections::EStatus::success, token, 0u, second);
        active(0u, second, token);
        return token;
    }
    void close(const unsigned source, const connections::SToken token)
    {
        invoke(source, [&](const modules::CCommunication& communication)
        {
            modules::SExecutionIntent intent;
            intent.kind = modules::SExecutionIntent::EKind::close_connection;
            intent.connection = token;
            require(test, (communication.submit(intent) == modules::ESubmission::accepted), "participant close accepted");
        });
        turns();
    }
    void release_request()
    {
        require(test, (held_source < 4u), "delayed request was captured");
        route(held_source, held);
        held_source = 4u;
        turns();
    }
    void stop_one(const unsigned index)
    {
        clients[index].preamble->request_stop(modules::EExecutionStop::requested);
        turns();
        require(test, (clients[index].preamble->destroyed() && (peers[index].destroyed == 1u)), "runtime destroyed once");
        running[index] = mapped[index] = false;
    }
    void stop()
    {
        require(test, (held_source == 4u), "no delayed request abandoned");
        connections.close_all();
        turns();
        require(test, connections.empty(), "all connections and results retired");
        for (unsigned index = 0u; index < 4u; ++index)
        {
            if (running[index]) stop_one(index);
            require(test, !clients[index].endpoint->notification_pins, "all notification pins released");
            totals(index, submissions[index]);
            for (unsigned entry = 0u; entry < peers[index].count; ++entry)
            {
                const SConnection& slot = peers[index].slots[entry];
                require(test, ((slot.closing == 1u) && (slot.retired == 1u)), "each offered token closes and retires once");
            }
        }
        if (allocations.count) require(test, allocations.released(allocations.count), "all transport backing released");
        require(test, (restrictions.leave(restriction) == modules::ERestrictionStatus::success), "release deadline restriction");
        require(test, restrictions.end_invocation(), "end deadline restriction");
    }
};

threading::CErasedPodMsg payload(const module_ids::id_type module, const unsigned sequence)
{
    return threading::make_pod_message(static_cast<std::int32_t>(sequence),
        modules::RunTestsResult{ module, modules::ETestRunStatus::success, sequence, (sequence ^ 0x5a5au), (sequence + 17u) });
}

void exchange(SFixture& fixture, const unsigned source, const unsigned destination,
    const connections::SToken token, const bool bulk = false)
{
    fixture.active(source, destination, token);
    const unsigned before = fixture.peers[destination].slot(token).received;
    fixture.invoke(source, [&](const modules::CCommunication& communication)
    {
        if (bulk)
        {
            const memory::CMemoryView view = communication.producer_data(token);
            require(fixture.test, (view && (view.bytes() == 129u)), "negotiated producer retains usable bulk view");
            std::memset(view.data(), 42, view.bytes());
            require(fixture.test, (communication.publish_bulk(token) == connections::EBulkPublish::published), "negotiated bulk publishes");
        }
        else
        {
            require(fixture.test, (communication.submit({ modules::SDestination::EKind::peer, fixture.address(destination), token },
                payload(fixture.clients[source].module, before)) == modules::ESubmission::accepted), "negotiated POD publishes");
        }
    });
    fixture.turns();
    if (bulk)
    {
        fixture.invoke(destination, [&](const modules::CCommunication& communication)
        {
            require(fixture.test, communication.discard_and_acquire(token), "negotiated consumer acquires");
            const memory::CMemoryConstView view = communication.consumer_data(token);
            require(fixture.test, (view && (view.bytes() == 129u)), "negotiated consumer retains configured view");
            const unsigned char* const bytes = static_cast<const unsigned char*>(view.data());
            for (unsigned index = 0u; index < 129u; ++index)
            {
                require(fixture.test, (bytes[index] == 42u), "negotiated bulk payload preserved");
            }
            (void)communication.discard_and_acquire(token);
        });
    }
    else require(fixture.test, (fixture.peers[destination].slot(token).received == (before + 1u)), "negotiated POD delivered exactly once");
}

void reciprocal(SFixture& fixture, const bool reject)
{
    fixture.request(0u, 0u, 1u, 11);
    fixture.request(1u, 1u, 0u, 22);
    fixture.request(2u, 0u, 1u, 33);
    fixture.request(2u, 1u, 0u, 44);
    fixture.turns();
    require(fixture.test, ((fixture.peers[0].count == 1u) && (fixture.peers[1].count == 1u) &&
        !fixture.peers[2].count), "reciprocal requests share one participant handshake");
    const connections::SToken token = fixture.peers[0].slots[0].token;
    require(fixture.test, (token.value && (token.value == fixture.peers[1].slots[0].token.value)), "reciprocal offers share a token");
    fixture.totals(0u, 0u);
    fixture.totals(1u, 0u);
    fixture.totals(2u, 1u);
    fixture.result(2u, 0u, 44, connections::EStatus::busy, {}, 1u, 0u);
    fixture.peers[0].allow_consent = true;
    fixture.turns();
    require(fixture.test, (!fixture.peers[0].slot(token).available && !fixture.peers[1].slot(token).available), "one consent cannot activate shared handshake");
    fixture.totals(0u, 0u);
    fixture.totals(1u, 0u);
    fixture.totals(2u, 1u);
    fixture.peers[1].decision = reject ? connections::EStatus::rejected : connections::EStatus::success;
    fixture.peers[1].allow_consent = true;
    fixture.turns();
    const connections::EStatus expected = reject ? connections::EStatus::rejected : connections::EStatus::success;
    fixture.totals(0u, 1u);
    fixture.totals(1u, 1u);
    fixture.totals(2u, 2u);
    fixture.result(0u, 0u, 11, expected, token, 0u, 1u);
    fixture.result(1u, 0u, 22, expected, token, 1u, 0u);
    fixture.result(2u, 1u, 33, expected, token, 0u, 1u);
    require(fixture.test, !fixture.peers[2].count, "requester never becomes a participant");
    if (reject)
    {
        require(fixture.test, (fixture.connections.empty() && !fixture.allocations.count &&
            !fixture.peers[0].slot(token).available && !fixture.peers[1].slot(token).available), "shared rejection leaves no activation or backing");
    }
    else
    {
        fixture.invoke(2u, [&](const modules::CCommunication& communication)
        {
            modules::SExecutionIntent intent;
            intent.kind = modules::SExecutionIntent::EKind::close_connection;
            intent.connection = token;
            require(fixture.test, (communication.submit(intent) == modules::ESubmission::no_pipe), "requester has no facade close authority");
        });
        fixture.connections.close(fixture.clients[2], token, connections::EStatus::cancelled);
        fixture.turns();
        exchange(fixture, 0u, 1u, token);
        fixture.request(1u, 1u, 0u, 55);
        fixture.turns();
        fixture.totals(1u, 2u);
        fixture.result(1u, 1u, 55, connections::EStatus::already_connected, token, 1u, 0u);
    }
}

void bulk_negotiation(SFixture& fixture, const unsigned producer)
{
    const connections::SToken pod = fixture.establish(1u, 1);
    fixture.peers[0].allow_consent = fixture.peers[1].allow_consent = false;
    const connections::SBulkConfiguration bulk{ 129u, fixture.clients[producer].module };
    const std::uint32_t version = (producer == 0u) ? 1u : 2u;
    fixture.request(0u, 0u, 1u, 10, bulk, version);
    fixture.turns();
    require(fixture.test, ((fixture.peers[0].count == 2u) && (fixture.peers[1].count == 2u)), "one bulk offer coexists with POD");
    const connections::SToken token = fixture.peers[0].slots[1].token;
    fixture.request(1u, 1u, 0u, 20, { 257u, bulk.producer }, version);
    fixture.turns();
    fixture.result(1u, 0u, 20, connections::EStatus::configuration_mismatch, {}, 1u, 0u);
    fixture.request(1u, 1u, 0u, 21, { 129u, fixture.clients[1u - producer].module }, version);
    fixture.turns();
    fixture.result(1u, 1u, 21, connections::EStatus::configuration_mismatch, {}, 1u, 0u);
    fixture.request(1u, 1u, 0u, 22, bulk, (version + 1u));
    fixture.turns();
    fixture.result(1u, 2u, 22, connections::EStatus::version_mismatch, {}, 1u, 0u);
    fixture.totals(0u, 1u);
    fixture.totals(1u, 3u);
    fixture.request(1u, 1u, 0u, 23, bulk, version);
    fixture.turns();
    require(fixture.test, ((fixture.peers[0].count == 2u) && (fixture.peers[1].count == 2u) &&
        (fixture.peers[1].slots[1].token.value == token.value)), "bulk matches share token independently of POD");
    fixture.peers[0].allow_consent = fixture.peers[1].allow_consent = true;
    fixture.turns();
    fixture.totals(0u, 2u);
    fixture.totals(1u, 4u);
    fixture.result(0u, 1u, 10, connections::EStatus::success, token, 0u, 1u);
    fixture.result(1u, 3u, 23, connections::EStatus::success, token, 1u, 0u);
    exchange(fixture, producer, (1u - producer), token, true);
    exchange(fixture, 0u, 1u, pod);
    fixture.request(1u, 1u, 0u, 24, bulk, version);
    fixture.turns();
    fixture.totals(1u, 5u);
    fixture.result(1u, 4u, 24, connections::EStatus::already_connected, token, 1u, 0u);
    fixture.close(0u, token);
    exchange(fixture, 1u, 0u, pod);
}

void invalid_requests(SFixture& fixture)
{
    const connections::SBulkConfiguration configurations[]{
        { 0u, module_ids::executive }, { UINT64_MAX, module_ids::executive },
        { memory::k_byte_size_ceiling, module_ids::executive }, { 129u, module_ids::audio } };
    unsigned count = 0u;
    for (const connections::SBulkConfiguration configuration : configurations)
    {
        fixture.request(0u, 0u, 1u, 7, configuration);
        fixture.turns();
        fixture.result(0u, count++, 7, connections::EStatus::invalid_request, {}, 0u, 1u);
        fixture.totals(0u, count);
    }
    const connections::EPodAdmission structural = connections::EPodAdmission::same_module_structural;
    for (const connections::EPodAdmission mode : { structural, static_cast<connections::EPodAdmission>(UINT32_MAX) })
    {
        fixture.request(0u, 0u, 1u, 7, {}, 1u, modules::ESubmission::accepted, mode);
        fixture.turns();
        fixture.result(0u, count++, 7, connections::EStatus::invalid_request, {}, 0u, 1u);
    }
    fixture.request(0u, 0u, 1u, 7, { 129u, module_ids::executive }, 1u, modules::ESubmission::accepted, structural);
    fixture.turns();
    fixture.result(0u, count++, 7, connections::EStatus::invalid_request, {}, 0u, 1u);
    fixture.request(0u, 0u, 1u, 7, { 129u, module_ids::executive }, 0u);
    fixture.turns();
    fixture.result(0u, count++, 7, connections::EStatus::invalid_request, {}, 0u, 1u);
    fixture.totals(0u, count);
    for (const std::uint32_t version : { 0u, 2u })
    {
        fixture.request(0u, 0u, 1u, 7, {}, version);
        fixture.turns();
        fixture.result(0u, count++, 7, version ? connections::EStatus::version_mismatch : connections::EStatus::invalid_request, {}, 0u, 1u);
        fixture.totals(0u, count);
    }
    fixture.request(0u, 0u, 0u, 7);
    fixture.turns();
    fixture.result(0u, count++, 7, connections::EStatus::invalid_request, {}, 0u, 0u);
    fixture.mapped[2] = false; // The driver's address registry has no endpoint here.
    fixture.request(0u, 0u, 2u, 7);
    fixture.turns();
    fixture.result(0u, count++, 7, connections::EStatus::unavailable, {}, 0u, 2u);
    fixture.mapped[2] = true;
    fixture.totals(0u, count);
    require(fixture.test, (fixture.connections.empty() && !fixture.allocations.count &&
        !fixture.peers[0].count && !fixture.peers[1].count), "invalid requests expose no connection or transport");
    const connections::SToken token = fixture.establish(1u, 7);
    exchange(fixture, 0u, 1u, token);
}

void unavailable(SFixture& fixture)
{
    fixture.request(0u, 0u, 1u, 7);
    fixture.turns();
    fixture.totals(0u, 1u);
    fixture.result(0u, 0u, 7, connections::EStatus::unavailable, {}, 0u, 1u);
    require(fixture.test, (fixture.connections.empty() && !fixture.allocations.count &&
        !fixture.peers[0].count && !fixture.peers[1].count), "unregistered participant receives no offer");
    fixture.invoke(1u, [&](const modules::CCommunication& communication)
    {
        modules::SExecutionIntent intent;
        intent.kind = modules::SExecutionIntent::EKind::participate;
        intent.correlation = 0;
        require(fixture.test, (communication.submit(intent) == modules::ESubmission::accepted), "late participation accepted");
    });
    fixture.turns();
    require(fixture.test, (fixture.peers[1].participation == 1u), "late participant registered once");
    const connections::SToken token = fixture.establish(1u, 7);
    exchange(fixture, 0u, 1u, token);
}

void correlations(SFixture& fixture)
{
    for (unsigned index = 0u; index < 48u; ++index)
    {
        fixture.request(0u, 0u, 0u, 7);
        fixture.turns();
        fixture.totals(0u, (index + 1u));
        fixture.result(0u, index, 7, connections::EStatus::invalid_request, {}, 0u, 0u);
        require(fixture.test, fixture.connections.empty(), "reused rejected correlation leaves no request");
    }
    fixture.request(0u, 0u, 1u, 7);
    const std::uint32_t controls = fixture.clients[0].channel->lifecycle.to_host.readable_count();
    fixture.request(0u, 0u, 1u, 7, {}, 1u, modules::ESubmission::invalid);
    require(fixture.test, (fixture.clients[0].channel->lifecycle.to_host.readable_count() == controls), "live correlation rejection emits no control");
    fixture.turns();
    fixture.totals(0u, 48u);
    require(fixture.test, ((fixture.peers[0].count == 1u) && (fixture.peers[1].count == 1u)), "live correlation retains original handshake only");
    fixture.peers[0].allow_consent = fixture.peers[1].allow_consent = true;
    fixture.turns();
    const connections::SToken token = fixture.peers[0].slots[0].token;
    fixture.totals(0u, 49u);
    fixture.result(0u, 48u, 7, connections::EStatus::success, token, 0u, 1u);
    fixture.request(0u, 0u, 1u, 7);
    fixture.turns();
    fixture.totals(0u, 50u);
    fixture.result(0u, 49u, 7, connections::EStatus::already_connected, token, 0u, 1u);
    exchange(fixture, 0u, 1u, token);
}

void delayed(SFixture& fixture, const bool bulk, const unsigned stage)
{
    const connections::SBulkConfiguration configuration = bulk ? connections::SBulkConfiguration{ 129u, module_ids::executive } : connections::SBulkConfiguration{};
    fixture.hold_request = 1u;
    fixture.request(0u, 0u, 1u, 7, configuration);
    fixture.request(1u, 1u, 0u, 9, configuration);
    fixture.peers[0].allow_consent = fixture.peers[1].allow_consent = true;
    fixture.turns();
    fixture.totals(0u, 1u);
    fixture.totals(1u, 0u);
    require(fixture.test, (fixture.held_source == 1u), "real delayed request retained by driver");
    const connections::SToken old = fixture.peers[0].result[0].connection;
    fixture.result(0u, 0u, 7, connections::EStatus::success, old, 0u, 1u);
    fixture.active(0u, 1u, old);
    fixture.peers[1].slot(old).allow_ack = false;
    fixture.close(0u, old);
    if (stage == 0u)
    {
        fixture.release_request();
        fixture.totals(1u, 1u);
        fixture.result(1u, 0u, 9, connections::EStatus::closing, {}, 1u, 0u);
    }
    fixture.peers[1].slot(old).allow_ack = true;
    fixture.turns();
    require(fixture.test, fixture.connections.empty(), "original delayed-request transport retired");
    if (stage != 0u)
    {
        if (stage == 1u) fixture.connections.close_admission();
        fixture.release_request();
        fixture.totals(1u, 1u);
        if (stage == 1u)
        {
            fixture.result(1u, 0u, 9, connections::EStatus::closing, {}, 1u, 0u);
            require(fixture.test, fixture.connections.empty(), "closed admission rejects delayed request without successor");
        }
        else
        {
            const connections::SToken successor = fixture.peers[1].result[0].connection;
            require(fixture.test, (successor.value && (successor.value != old.value)), "delayed request establishes a fresh token");
            fixture.result(1u, 0u, 9, connections::EStatus::success, successor, 1u, 0u);
            exchange(fixture, 0u, 1u, successor, bulk);
        }
    }
}

void same_module(SFixture& fixture, const bool distinct_instance)
{
    using connections::EPodAdmission;
    using connections::EStatus;
    using modules::ESubmission;
    constexpr EPodAdmission structural = EPodAdmission::same_module_structural;
    constexpr EPodAdmission registered = EPodAdmission::registered_system;
    const auto request = [&](const unsigned source, const unsigned first, const unsigned second, const EPodAdmission mode)
    {
        fixture.request(source, first, second, 7, {}, 1u, ESubmission::accepted, mode);
        fixture.turns();
    };
    request(2u, 0u, 1u, structural);
    if (distinct_instance)
    {
        fixture.result(2u, 0u, 7, EStatus::invalid_request, {}, 0u, 1u);
        return;
    }
    const connections::SToken token = fixture.peers[0].slots[0].token;
    require(fixture.test, (token.value && (fixture.peers[1].slots[0].token.value == token.value) &&
        (fixture.peers[0].slots[0].mode == structural) && (fixture.peers[1].slots[0].mode == structural)),
        "third-party requester offers structural mode to both exact siblings");
    request(1u, 1u, 0u, registered);
    fixture.result(1u, 0u, 7, EStatus::configuration_mismatch, {}, 1u, 0u);
    request(1u, 1u, 0u, structural);
    fixture.peers[0].allow_consent = true;
    fixture.turns();
    fixture.totals(2u, 0u);
    fixture.peers[1].allow_consent = true;
    fixture.turns();
    fixture.result(2u, 0u, 7, EStatus::success, token, 0u, 1u);
    fixture.result(1u, 1u, 7, EStatus::success, token, 1u, 0u);
    fixture.active(0u, 1u, token);
    request(2u, 1u, 0u, structural);
    fixture.result(2u, 1u, 7, EStatus::already_connected, token, 1u, 0u);
    request(2u, 0u, 1u, registered);
    fixture.result(2u, 2u, 7, EStatus::configuration_mismatch, {}, 0u, 1u);

    const threading::CErasedPodMsg local = threading::make_pod_message(5, test_environment::STestAssetSaveState{});
    const threading::CErasedPodMsg unknown_local = threading::make_pod_message(6, connection_request_types::SUnknownLocal{});
    const threading::CErasedPodMsg unknown_system = threading::make_pod_message(7, connection_request_types::SUnknownSystem{});
    host::CModulePodPipe configured{ module_ids::executive, structural };
    host::CModulePodPipe default_pipe{ module_ids::executive };
    require(fixture.test, (configured.initialise(fixture.memory, 32u) && default_pipe.initialise(fixture.memory, 32u)), "initialise concrete rings");
    const modules::SDestination direct{ modules::SDestination::EKind::connection, {}, token };
    for (const threading::CErasedPodMsg& message : { local, unknown_local, unknown_system })
    {
        require(fixture.test, (configured.post(message) == host::EModulePipePost::published), "configured ring admits structurally valid identity");
        require(fixture.test, (default_pipe.post(message) == host::EModulePipePost::invalid), "default ring rejects local and unregistered identity");
        fixture.invoke(0u, [&](const modules::CCommunication& communication)
        {
            require(fixture.test, (communication.submit(direct, message) == ESubmission::accepted), "configured facade publishes");
            require(fixture.test, (communication.submit({}, message) == ESubmission::invalid), "Host rejects local and unregistered identity");
            require(fixture.test, (communication.submit({ modules::SDestination::EKind::self, {}, {} }, message) == ESubmission::invalid),
                "self route retains system-only admission");
        });
    }
    require(fixture.test, (configured.post({}) == host::EModulePipePost::invalid), "configured ring rejects malformed identity");
    fixture.invoke(1u, [&](const modules::CCommunication& communication)
    {
        require(fixture.test, (communication.submit(direct, threading::CErasedPodMsg{}) == ESubmission::invalid),
            "configured facade rejects malformed identity");
    });
    fixture.turns();
    const SConnection& receiver = fixture.peers[1].slot(token);
    require(fixture.test, ((receiver.local == 1u) && (receiver.rejected == 2u) &&
        (receiver.unsupported[0] == unknown_local.query_message_type_id()) && (receiver.unsupported[1] == unknown_system.query_message_type_id())),
        "receiver distinguishes supported local traffic from both unknown identities");
    exchange(fixture, 1u, 0u, token);
    fixture.peers[1].direct_input = false;
    fixture.turns();
    fixture.invoke(0u, [&](const modules::CCommunication& communication)
    {
        for (std::uint32_t index = 0u; index < host::k_module_pod_capacity; ++index)
        {
            require(fixture.test, (communication.submit(direct, local) == ESubmission::accepted), "configured ring accepts to capacity");
        }
        require(fixture.test, (communication.submit(direct, local) == ESubmission::busy), "full configured ring retains sender ownership");
    });
    fixture.peers[1].direct_input = true;
    fixture.turns(host::k_module_pod_capacity);
    fixture.invoke(0u, [&](const modules::CCommunication& communication)
    {
        require(fixture.test, (communication.submit(direct, local) == ESubmission::accepted), "retry accepted after receiver drained");
    });
    fixture.turns();
    require(fixture.test, (receiver.local == (host::k_module_pod_capacity + 2u)), "all accepted messages arrive exactly once");
    fixture.close(0u, token);
    fixture.stop_one(1u);
    fixture.start(3u);
    fixture.turns();
    fixture.peers[3].allow_consent = true;
    const connections::SToken next = fixture.establish(3u, 8);
    require(fixture.test, ((next.value != token.value) && (fixture.peers[3].slot(next).mode == registered)),
        "new exact endpoint receives fresh consent and default policy");
    fixture.invoke(0u, [&](const modules::CCommunication& communication)
    {
        require(fixture.test, (communication.submit(direct, local) == ESubmission::no_pipe), "stale structural authority retired");
        const modules::SDestination replacement{ modules::SDestination::EKind::connection, {}, next };
        for (const threading::CErasedPodMsg& message : { local, unknown_local, unknown_system })
        {
            require(fixture.test, (communication.submit(replacement, message) == ESubmission::invalid), "same-instance default facade rejects identity");
        }
    });
    request(2u, 0u, 3u, structural);
    fixture.result(2u, 3u, 7, EStatus::configuration_mismatch, {}, 0u, 3u);
    exchange(fixture, 0u, 3u, next);
}

void configured_fault(SFixture& fixture, const bool changed_mode, const bool capacity)
{
    fixture.install_fault = changed_mode ? SFixture::EInstallFault::changed_mode : SFixture::EInstallFault::failed_wake;
    fixture.peers[0].allow_consent = fixture.peers[1].allow_consent = true;
    fixture.request(2u, 0u, 1u, 7, {}, 1u, modules::ESubmission::accepted, connections::EPodAdmission::same_module_structural);
    fixture.turns();
    if (changed_mode)
    {
        require(fixture.test, (fixture.peers[0].slots[0].consent_sent && fixture.peers[1].slots[0].consent_sent &&
            !fixture.peers[0].slots[0].available && !fixture.peers[1].slots[0].available), "a changed install cannot activate a consented token");
    }
    else if (capacity)
    {
        const connections::SToken token = fixture.altered.token;
        fixture.active(0u, 1u, token);
        fixture.invoke(1u, [&](const modules::CCommunication& communication)
        {
            const modules::SDestination destination{ modules::SDestination::EKind::connection, {}, token };
            const threading::CErasedPodMsg local = threading::make_pod_message(47, test_environment::STestAssetSaveState{});
            require(fixture.test, (communication.submit(destination, local) == modules::ESubmission::accepted), "publish once");
        });
        fixture.process(0u);
        require(fixture.test, (!fixture.altered.incoming->readable_count() && !fixture.peers[0].slot(token).local),
            "failed capacity wake consumes once without dispatching before stop");
    }
    else
    {
        const connections::SToken token = fixture.altered.token;
        fixture.active(0u, 1u, token);
        fixture.invoke(0u, [&](const modules::CCommunication& communication)
        {
            const modules::SDestination destination{ modules::SDestination::EKind::connection, {}, token };
            const threading::CErasedPodMsg local = threading::make_pod_message(47, test_environment::STestAssetSaveState{});
            const modules::ESubmission result = communication.submit(destination, local);
            require(fixture.test, ((result == modules::ESubmission::published_wake_failed) && modules::accepted(result)),
                "signal failure reports ownership already transferred");
            require(fixture.test, (fixture.altered.outgoing->readable_count() == 1u), "exactly one queued item survives failed wake");
        });
        //  Run the peer against its durable lane before routing the sender's close.
        fixture.process(1u);
        require(fixture.test, (fixture.peers[1].slot(token).local == 1u), "peer receives the single publication without replay");
    }
    require(fixture.test, fixture.clients[0].preamble->failed(), "the real Host preamble latches the injected failure");
    fixture.turns();
    if (!changed_mode)
    {
        require(fixture.test, (fixture.peers[0].stopping && !fixture.failed_wake.reader().failed() &&
            (fixture.successor.failure.load() == threading::EEndpointFailure::wake_failed)), "stop after peer wake failure");
        const std::uint32_t before = fixture.epoch.get_word();
        fixture.failed_wake.reader().clear_pending();
        require(fixture.test, (before && fixture.failed_wake.endpoint().signal() && (fixture.epoch.get_word() != before)),
            "cleanup still wakes the healthy epoch");
        fixture.epoch.release_control();
    }
}

void replacement(SFixture& fixture, const bool bulk)
{
    const connections::SBulkConfiguration configuration = bulk ? connections::SBulkConfiguration{ 129u, module_ids::executive } : connections::SBulkConfiguration{};
    const connections::SToken old = fixture.establish(1u, 1, configuration);
    fixture.close(0u, old);
    fixture.stop_one(1u);
    require(fixture.test, fixture.connections.empty(), "old endpoint detached after complete retirement");
    fixture.start(3u);
    fixture.turns();
    fixture.watch_begin = fixture.allocations.count;
    const connections::SToken current = fixture.establish(3u, 2, configuration);
    fixture.watch_end = fixture.allocations.count;
    require(fixture.test, ((fixture.address(1u) == fixture.address(3u)) &&
        (fixture.clients[1].identity.value != fixture.clients[3].identity.value) && (old.value != current.value)), "same address replacement has fresh identity and token");
    fixture.connections.close(fixture.clients[1], current, connections::EStatus::cancelled);
    fixture.connections.close(fixture.clients[0], old, connections::EStatus::cancelled);
    fixture.turns();
    fixture.active(0u, 3u, current);
    fixture.invoke(0u, [&](const modules::CCommunication& communication)
    {
        const modules::SDestination stale{ modules::SDestination::EKind::peer, fixture.address(3u), old };
        require(fixture.test, (!communication.query(stale).token.value &&
            (communication.submit(stale, payload(fixture.clients[0].module, 0u)) == modules::ESubmission::no_pipe)), "old routing token cannot select replacement address");
        require(fixture.test, (!communication.producer_data(old) && !communication.consumer_data(old) &&
            !communication.discard_and_acquire(old) && (communication.publish_bulk(old) == connections::EBulkPublish::inactive)), "retired bulk token has no replacement authority");
    });
    exchange(fixture, 0u, 3u, current, bulk);
    const connections::SToken data = bulk ? fixture.establish(3u, 3) : current;
    exchange(fixture, 3u, 0u, data);
    fixture.peers[3].slot(current).allow_ack = false;
    for (unsigned index = 0u; index < 4u; ++index) fixture.watch_pins[index] = fixture.clients[index].endpoint->notification_pins;
    fixture.watching = true;
    fixture.close(0u, current);
    fixture.connections.quiescent(fixture.clients[1], current);
    fixture.turns();
    require(fixture.test, !fixture.peers[3].slot(current).retired, "stale endpoint cannot acknowledge successor quiescence");
    fixture.watching = false;
    fixture.peers[3].slot(current).allow_ack = true;
    fixture.turns();
    for (unsigned block = fixture.watch_begin; block < fixture.watch_end; ++block)
    {
        require(fixture.test, fixture.allocations.backing[block].released, "successor backing released after genuine quiescence");
    }
    if (bulk) exchange(fixture, 3u, 0u, data);
}
}

int run_connection_request_tests(const char* const case_name)
{
    const bool success = std::strcmp(case_name, "pod-reciprocal") == 0;
    const bool reject = std::strcmp(case_name, "pod-rejected") == 0;
    const bool first = std::strcmp(case_name, "bulk-first") == 0;
    const bool second = std::strcmp(case_name, "bulk-second") == 0;
    const bool invalid = std::strcmp(case_name, "invalid") == 0;
    const bool siblings = std::strcmp(case_name, "same-module") == 0;
    const bool distinct = std::strcmp(case_name, "distinct-instance") == 0;
    const bool changed_mode = std::strcmp(case_name, "changed-mode") == 0;
    const bool failed_wake = std::strcmp(case_name, "configured-wake-failure") == 0;
    const bool unregistered = std::strcmp(case_name, "unavailable") == 0;
    const bool correlation = std::strcmp(case_name, "correlations") == 0;
    const bool bulk = std::strncmp(case_name, "bulk-", 5u) == 0;
    const bool pod = std::strncmp(case_name, "pod-", 4u) == 0;
    const char* const scenario = case_name + (bulk ? 5u : (pod ? 4u : 0u));
    const bool closing = std::strcmp(scenario, "delayed-closing") == 0;
    const bool closed = std::strcmp(scenario, "delayed-closed") == 0;
    const bool successor = std::strcmp(scenario, "delayed-successor") == 0;
    const bool replace = std::strcmp(scenario, "replacement") == 0;
    if (!success && !reject && !first && !second && !invalid && !siblings && !distinct && !changed_mode && !failed_wake && !unregistered && !correlation &&
        !((bulk || pod) && (closing || closed || successor || replace)))
    {
        std::cerr << "Unknown connection-requests case: " << case_name << '\n';
        return 1;
    }
    TTestContext ctx;
    SAllocations ledger;
    memory::CMemoryAllocator allocator{ &ledger, &SAllocations::allocate, &SAllocations::free };
    memory::CMemoryContext memory{ allocator };
    for (unsigned pass = 0u; pass < (failed_wake ? 2u : 1u); ++pass)
    {
        const tests::TMemoryContextScope scope{ &memory };
        SFixture fixture{ ctx, memory, ledger, unregistered, (siblings || distinct || changed_mode || failed_wake), distinct };
        if (success || reject) reciprocal(fixture, reject);
        else if (first || second) bulk_negotiation(fixture, first ? 0u : 1u);
        else if (invalid) invalid_requests(fixture);
        else if (siblings || distinct) same_module(fixture, distinct);
        else if (changed_mode || failed_wake) configured_fault(fixture, changed_mode, (pass != 0u));
        else if (unregistered) unavailable(fixture);
        else if (correlation) correlations(fixture);
        else if (replace) replacement(fixture, bulk);
        else delayed(fixture, bulk, closing ? 0u : (closed ? 1u : 2u));
        fixture.stop();
    }
    require(ctx, memory.is_attribution_empty(), "all fixture attribution released");
    require(ctx, (ledger.allocated == ledger.freed), "all fixture allocations balanced");
    return ctx.report("ConnectionRequests");
}
