
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    lifetime.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    06 Dec 26
//
//  Drive the production worker adapters with held access, FIFO pressure and exact retirement.

#include "framework/system/system_ids.hpp"
#include "tests/environment/local_type_ids.hpp"
#include "tests/vulkan_audit/controlled.hpp"
#include "rendering/runtime/render_worker.hpp"
#include <thread>
#include <vector>

namespace vulkan_tests
{

using modules::EExecutionEvent;
using modules::ESubmission;
using modules::SExecutionIntent;

struct SLane
{
    std::vector<threading::CErasedPodMsg> messages;
    bool busy{}, return_busy{}, ack_busy{}, acknowledged{};
    static ESubmission MV_STD_ABI_CALL post(void* const cookie, const modules::SDestination& destination,
        const threading::CErasedPodMsg& message) noexcept
    {
        SLane& lane = *static_cast<SLane*>(cookie);
        SMessage described;
        if (message.copy_payload_to(described))
        {
            std::cout << "post token " << destination.token.value << " slot " << message.query_async_slot()
                << " message " << static_cast<unsigned>(described.kind) << " generation " << described.generation
                << " grant " << described.grant << " busy " << (lane.busy || (lane.return_busy && (described.kind == EMessage::returned))) << '\n';
            if (lane.return_busy && (described.kind == EMessage::returned))
            {
                return ESubmission::busy;
            }
        }
        else std::cout << "post RequestsClosed busy " << lane.busy << '\n';
        if (destination.token.value != 71u)
        {
            return ESubmission::invalid;
        }
        if (lane.busy) return ESubmission::busy;
        lane.messages.push_back(message);
        return ESubmission::accepted;
    }
    static ESubmission MV_STD_ABI_CALL intent(void* const cookie, const SExecutionIntent& intent) noexcept
    {
        SLane& lane = *static_cast<SLane*>(cookie);
        if (intent.kind == SExecutionIntent::EKind::connection_quiescent)
        {
            std::cout << "ack token " << intent.connection.value << " busy " << lane.ack_busy << '\n';
            if (lane.ack_busy) return ESubmission::busy;
            lane.acknowledged = true;
        }
        return ESubmission::accepted;
    }
};
static const modules::SCommunicationV1 facade{ &SLane::post, nullptr, &SLane::intent };

class CTestOwner : public COwnerPeer
{
public:
    explicit CTestOwner(const modules::SExecutionContext&) noexcept : COwnerPeer{ functions() } {}
private:
    static const SLoader& functions() noexcept
    {
        static const SLoader value = loader();
        return value;
    }
};

struct SPrepDomain : rendering::SRenderingWork
{
    using SRenderingWork::SRenderingWork;
    static constexpr thread_ids::id_type k_thread = thread_ids::render_prep;
};

template<typename Domain, typename Peer>
class TEndpoint
{
    // The worker creation context is stable throughout the fixture.
public:
    TEndpoint() noexcept : m_configuration{ { 8u }, Domain::k_thread }, communication{ facade, &lane },
        m_context{ make_context() }, worker{ m_context } {}
    bool event(const EExecutionEvent kind, const modules::SExecutionNotification& notice = {},
        const threading::CErasedPodMsg* const message = nullptr, const std::uint64_t token = 71u)
    {
        modules::SInvocation invocation;
        invocation.event = kind;
        invocation.notification = notice;
        invocation.message = message;
        invocation.source = { connections::SSource::EKind::direct, link().peer, link().first, { token } };
        const bool ok = worker.dispatch(invocation, progress) == modules::EExecutionStatus::success;
        std::cout << (prep ? "RenderPrep" : "Rendering") << " event " << static_cast<unsigned>(kind) << " token " << token
            << " ok " << ok << " disposition " << static_cast<unsigned>(progress.disposition)
            << " native instances " << driver().live << " destroys " << driver().destroys << " unloads " << driver().unloads << '\n';
        return ok;
    }
    modules::SExecutionNotification link() const noexcept
    {
        modules::SExecutionNotification notice;
        notice.connection = { 71u };
        notice.first = { prep ? 9u : 10u };
        notice.peer = system_ids::ops::make_system_id(module_ids::rendering, (prep ? thread_ids::rendering : thread_ids::render_prep));
        notice.pod_admission = connections::EPodAdmission::same_module_structural;
        return notice;
    }
    void activate(tests::TTestContext& test)
    {
        TEST_EXPECT(test, event(EExecutionEvent::start));
        modules::SExecutionNotification ack;
        ack.correlation = 0;
        ack.connection_status = connections::EStatus::success;
        TEST_EXPECT(test, event(EExecutionEvent::participation, ack));
        TEST_EXPECT(test, event(EExecutionEvent::connection_offered, link()));
        TEST_EXPECT(test, event(EExecutionEvent::connection_available, link()));
    }
    void prepare(tests::TTestContext& test)
    {
        modules::SExecutionNotification notice;
        notice.first = m_context.endpoint;
        notice.instance = { 8u };
        notice.preparation = 41u;
        TEST_EXPECT(test, event(EExecutionEvent::prepare_shutdown, notice));
    }
    bool consume(const threading::CErasedPodMsg& message) { return event(EExecutionEvent::message, {}, &message); }
    threading::CErasedPodMsg pop()
    {
        if (lane.messages.empty()) std::_Exit(2);
        const threading::CErasedPodMsg next = lane.messages.front();
        lane.messages.erase(lane.messages.begin());
        return next;
    }
    SLane lane;
private:
    static constexpr bool prep = Domain::k_thread == thread_ids::render_prep;
    modules::SExecutionContext make_context() noexcept
    {
        modules::SExecutionContext ctx;
        ctx.creation_context = &m_configuration;
        ctx.communication = &communication;
        ctx.endpoint = { prep ? 10u : 9u };
        ctx.instance = { 8u };
        ctx.address = system_ids::ops::make_system_id(module_ids::rendering, Domain::k_thread);
        return ctx;
    }
    rendering::SWorkerConfiguration m_configuration;
public:
    modules::CCommunication communication;
    modules::SExecutionProgress progress;
private:
    modules::SExecutionContext m_context;
public:
    rendering::TRenderWorker<Domain, Peer> worker;
};

void lifetime_cases(tests::TTestContext& test, const char* const scenario)
{
    const auto is = [&](const char* const name) { return std::strcmp(scenario, name) == 0; };
    TEndpoint<rendering::SRenderingWork, CTestOwner> owner;
    TEndpoint<SPrepDomain, CPrepPeer> prep;
    owner.activate(test);
    prep.activate(test);
    COwnerPeer& rendering = owner.worker.peer_work();
    CPrepPeer& consumer = prep.worker.peer_work();
    TEST_EXPECT(test, !driver().opens);
    if (is("retry"))
    {
        TEST_EXPECT(test, rendering.begin(EControl::status, 0u, {}) == EOutcome::success);
        TEST_EXPECT(test, consumer.control(EControl::ensure, 0u, {}) == EOutcome::success);
        TEST_EXPECT(test, prep.event(EExecutionEvent::service_async));
        owner.lane.busy = true;
        TEST_EXPECT(test, owner.consume(prep.pop()) && owner.lane.messages.empty());
        owner.lane.busy = false;
        TEST_EXPECT(test, owner.event(EExecutionEvent::service_async));
        TEST_EXPECT(test, prep.consume(owner.pop()));
        SMessage busy;
        TEST_EXPECT(test, consumer.take_result(busy) && (busy.outcome == EOutcome::busy));
        TEST_EXPECT(test, rendering.take_result(busy) && (busy.control == EControl::status) && !driver().opens);
        driver().available = false;
        TEST_EXPECT(test, consumer.control(EControl::ensure, 0u, {}) == EOutcome::success);
        TEST_EXPECT(test, prep.event(EExecutionEvent::service_async));
        TEST_EXPECT(test, owner.consume(prep.pop()));
        TEST_EXPECT(test, prep.consume(owner.pop()));
        SMessage failure;
        TEST_EXPECT(test, consumer.take_result(failure) && (failure.outcome == EOutcome::unavailable_runtime));
        TEST_EXPECT(test, owner.progress.ready && prep.progress.ready && !driver().live);
        driver().available = true;
    }
    SConfig config;
    if (is("held-transition")) config.diagnostics = EDiagnostics::required;
    TEST_EXPECT(test, consumer.control(EControl::ensure, 0u, config) == EOutcome::success);
    TEST_EXPECT(test, prep.event(EExecutionEvent::service_async));
    TEST_EXPECT(test, owner.consume(prep.pop()));
    for (unsigned i = 0u; (i < 32u) && owner.lane.messages.empty(); ++i)
    {
        TEST_EXPECT(test, owner.event(EExecutionEvent::service_async));
    }
    SMessage result;
    TEST_EXPECT(test, prep.consume(owner.pop()));
    TEST_EXPECT(test, consumer.take_result(result) && (result.generation == 1u));
    TEST_EXPECT(test, consumer.request_access(result.generation) == EOutcome::success);
    TEST_EXPECT(test, prep.event(EExecutionEvent::service_async));
    TEST_EXPECT(test, owner.consume(prep.pop()));
    const threading::CErasedPodMsg granted = owner.pop();
    SMessage identity;
    TEST_EXPECT(test, granted.copy_payload_to(identity) && (identity.generation == 1u) && (identity.grant == 1u));
    if (is("held-transition"))
    {
        // The callback registered during creation and the promoted grant must share the same instance.
        TEST_EXPECT(test, identity.view && driver().callback_data &&
            (identity.view->diagnostic_context == driver().callback_data) &&
            (identity.view->observations == rendering.last_probe()));
    }
    SMessage wrong;
    wrong.kind = EMessage::returned;
    wrong.generation = 9u;
    wrong.grant = identity.grant;
    TEST_EXPECT(test, !rendering.receive(threading::make_pod_message(granted.query_async_slot(), wrong), false));
    wrong.generation = identity.generation;
    ++wrong.grant;
    TEST_EXPECT(test, !rendering.receive(threading::make_pod_message(granted.query_async_slot(), wrong), false));
    wrong.grant = identity.grant;
    wrong.size = sizeof(SMessage) - 1u;
    TEST_EXPECT(test, !rendering.receive(threading::make_pod_message(granted.query_async_slot(), wrong), false));
    wrong.size = sizeof(SMessage);
    ++wrong.version;
    TEST_EXPECT(test, !rendering.receive(threading::make_pod_message(granted.query_async_slot(), wrong), false));
    if (is("late-grant")) prep.prepare(test);
    const bool lost = is("held-loss") || is("grant-lost") || is("return-lost");
    if (!is("grant-lost")) TEST_EXPECT(test, prep.consume(granted));
    if (is("native-text")) native_text_preflight(test, rendering, consumer);
    const auto valid_call = [](void*, const SAccess& access) noexcept
    {
        std::uint32_t discarded{};
        return access.enumerate(access.instance, &discarded, nullptr) == VK_SUCCESS;
    };
    const bool transition = is("held-transition") || is("held-cancel");
    if (transition || is("held-loss") || is("held-prepare"))
    {
        struct SHold { std::atomic<bool> inside{}, release{}, returned{}; } gate;
        driver().during_query = [](void* const cookie) noexcept
        {
            SHold& hold = *static_cast<SHold*>(cookie);
            hold.inside.store(true);
            while (!hold.release.load()) std::this_thread::yield();
        };
        driver().query_context = &gate;
        std::thread native([&] { gate.returned.store(consumer.query(valid_call, nullptr)); });
        while (!gate.inside.load()) std::this_thread::yield();
        std::cout << "RenderPrep entered protected call with generation 1 grant 1\n";
        if (is("held-loss"))
        {
            owner.lane.ack_busy = true;
            TEST_EXPECT(test, !owner.event(EExecutionEvent::connection_closing, owner.link()));
            TEST_EXPECT(test, !owner.lane.acknowledged && driver().live);
            owner.lane.ack_busy = false;
            TEST_EXPECT(test, owner.event(EExecutionEvent::service_async));
            TEST_EXPECT(test, owner.lane.acknowledged && driver().live);
        }
        else if (is("held-prepare")) owner.prepare(test);
        else
        {
            TEST_EXPECT(test, rendering.begin(EControl::transition, 1u, {}) == EOutcome::success);
            for (unsigned i = 0u; i < 32u; ++i) TEST_EXPECT(test, owner.event(EExecutionEvent::service_async));
            TEST_EXPECT(test, !owner.lane.messages.empty() && (driver().creates == 1u));
            if (is("held-cancel")) rendering.cancel();
        }
        TEST_EXPECT(test, !driver().destroys && !driver().unloads);
        gate.release.store(true);
        native.join();
        driver().during_query = nullptr;
        driver().query_context = nullptr;
        TEST_EXPECT(test, gate.returned.load());
        std::cout << "RenderPrep protected call returned; instance still live " << driver().live << '\n';
    }
    if (lost)
    {
        if (is("return-lost"))
        {
            consumer.return_access();
            TEST_EXPECT(test, prep.event(EExecutionEvent::service_async));
            TEST_EXPECT(test, !prep.lane.messages.empty());
        }
        if (!is("held-loss")) TEST_EXPECT(test, !owner.event(EExecutionEvent::connection_closing, owner.link()));
        prep.lane.ack_busy = true;
        TEST_EXPECT(test, !prep.event(EExecutionEvent::connection_closing, prep.link()));
        TEST_EXPECT(test, !prep.lane.acknowledged && owner.lane.acknowledged);
        TEST_EXPECT(test, !consumer.query(valid_call, nullptr) && (driver().live == 1u));
        prep.lane.ack_busy = false;
        TEST_EXPECT(test, prep.event(EExecutionEvent::service_async));
        TEST_EXPECT(test, prep.lane.acknowledged);
        modules::SExecutionNotification stale = owner.link();
        ++stale.connection.value;
        TEST_EXPECT(test, !rendering.retired({ stale.connection, { 9u }, { 10u } }));
        TEST_EXPECT(test, owner.event(EExecutionEvent::stop) && !owner.progress.work_complete);
        TEST_EXPECT(test, driver().live && !driver().unloads);
        TEST_EXPECT(test, prep.event(EExecutionEvent::connection_retired, prep.link()));
        TEST_EXPECT(test, owner.event(EExecutionEvent::connection_retired, owner.link()));
        TEST_EXPECT(test, owner.progress.work_complete && !rendering.retired({ { 71u }, { 9u }, { 10u } }));
    }
    else if (transition)
    {
        TEST_EXPECT(test, prep.consume(owner.pop()));
        TEST_EXPECT(test, !consumer.query(valid_call, nullptr));
        TEST_EXPECT(test, owner.consume(prep.pop()));
        for (unsigned i = 0u; i < 8u; ++i) TEST_EXPECT(test, owner.event(EExecutionEvent::service_async));
        TEST_EXPECT(test, rendering.take_result(result) && result.old_retired);
        if (is("held-cancel"))
        {
            TEST_EXPECT(test, !result.generation && (result.outcome == EOutcome::cancelled) && (driver().creates == 1u));
        }
        else TEST_EXPECT(test, (result.generation == 2u) && (result.outcome == EOutcome::success));
        owner.prepare(test);
        TEST_EXPECT(test, prep.consume(owner.pop()));
        TEST_EXPECT(test, owner.consume(prep.pop()));
    }
    else
    {
        if (is("prep-marker-first"))
        {
            prep.lane.return_busy = true;
            prep.prepare(test);
            const threading::CErasedPodMsg marker = prep.pop();
            TEST_EXPECT(test, marker.is_payload_a<rendering::RequestsClosed>() && owner.consume(marker));
            prep.lane.return_busy = false;
            TEST_EXPECT(test, prep.event(EExecutionEvent::service_async));
        }
        else if (is("owner-marker-first") || is("retry") || is("native-text"))
        {
            owner.lane.busy = true;
            owner.prepare(test);
            TEST_EXPECT(test, owner.lane.messages.empty());
            owner.lane.busy = false;
            TEST_EXPECT(test, owner.event(EExecutionEvent::service_async));
        }
        else if (is("return-busy"))
        {
            prep.lane.busy = true;
            prep.prepare(test);
            TEST_EXPECT(test, prep.lane.messages.empty() && driver().live);
            prep.lane.busy = false;
            TEST_EXPECT(test, prep.event(EExecutionEvent::service_async));
        }
        else if (!is("late-grant") && !is("prep-marker-first") && !is("held-prepare"))
        {
            TEST_EXPECT(test, false);
            return;
        }
        for (unsigned turn = 0u; turn < 8u; ++turn)
        {
            while (!prep.lane.messages.empty()) TEST_EXPECT(test, owner.consume(prep.pop()));
            while (!owner.lane.messages.empty()) TEST_EXPECT(test, prep.consume(owner.pop()));
            TEST_EXPECT(test, owner.event(EExecutionEvent::service_async));
            TEST_EXPECT(test, prep.event(EExecutionEvent::service_async));
        }
        TEST_EXPECT(test, !consumer.query(valid_call, nullptr));
        TEST_EXPECT(test, !consumer.receive(granted, true));
        SMessage invalid;
        invalid.kind = EMessage::returned;
        invalid.generation = invalid.grant = 1u;
        TEST_EXPECT(test, !rendering.receive(threading::make_pod_message(1, invalid), true));
    }
    TEST_EXPECT(test, !driver().live && !driver().scope_error && ((driver().unloads + (is("retry") ? 1u : 0u)) == driver().opens));
}

}   //  namespace vulkan_tests
