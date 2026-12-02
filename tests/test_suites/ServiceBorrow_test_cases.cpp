
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    ServiceBorrow_test_cases.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    03 Nov 26
//
//  Publication, exact-instance protection, cancellation and two-sided retirement.

#include "framework/system/system_ids.hpp"
#include "tests/support/endpoint_fixture.hpp"
#include <cstring>
#include "host/runtime/services/service_router.hpp"
#include "framework/services/service_borrow_client.hpp"
#include "tests/support/test_context.hpp"
#include "framework/threading/messages/message_helpers.hpp"

namespace
{

using namespace services;
using tests::TTestContext;

static_assert(threading::CErasedPodMsg::is_payload_compatible_with<ReleaseServiceBorrow>());
static_assert(threading::CErasedPodMsg::is_payload_compatible_with<ServiceBorrowQuiescent>());
static_assert(threading::CErasedPodMsg::is_payload_compatible_with<CancelServiceRequest>());
static_assert(threading::CErasedPodMsg::is_payload_compatible_with<ServiceBorrowControl>());
static_assert(threading::CErasedPodMsg::is_payload_compatible_with<ServiceRequestCancelled>());

struct SFixture
{
    tests::SCommonEndpointFixture client{ module_ids::executive, 101u };
    tests::SCommonEndpointFixture replacement{ module_ids::executive, 102u };
    tests::SCommonEndpointFixture provider{ module_ids::rendering, 103u };
    host::CServiceRouter router;
    CServiceBorrowClient consumer;
    SServiceRoute route;
    unsigned descriptor{ 42u };
    SDispatchedCommand command;
    SServiceBorrow token;

    explicit SFixture(TTestContext& ctx)
    {
        client.phase = replacement.phase = provider.phase = host::EClientPhase::ready;
        const modules::SDeclaredService contract{ { 1u, 1u }, modules::EServiceDispatch::coordinator };
        const host::SServiceProvider advertisement{ &provider, &contract, 1u };
        TEST_EXPECT(ctx, client.reserve_replies(1u));
        open({ module_ids::rendering, 1u, 1u, { 1u } }, 1, client, &advertisement);
        OpenServiceResult result;
        TEST_EXPECT(ctx, client.received(0).copy_payload_to(result) && result.status == EServiceStatus::success);
        route = result.route;
        client.discard(1u);
    }

    void submit(TTestContext& ctx)
    {
        TEST_EXPECT(ctx, consumer.begin(route, { 1u }, 1u));
        TEST_EXPECT(ctx, client.reserve_replies(2u));
        ServiceRequest request;
        request.route = route;
        request.request.value = 1u;
        request.opcode = 1u;
        this->request(request, 4, client);
        observe(ctx);
        TEST_EXPECT(ctx, tests::receive_commands(router, provider, &command, 1u) == 1u);
    }

    void open(const OpenServiceRequest& request, const std::int32_t slot,
        host::SClientRecord& recipient, const host::SServiceProvider* const source)
    {
        host::CRetainedReplies::CDispatch dispatch{ *recipient.pending_replies, 1u };
        MV_ASSERT(dispatch);
        router.open(request, slot, recipient, source);
    }

    void close(const CloseServiceRequest& request, const std::int32_t slot, host::SClientRecord& recipient)
    {
        host::CRetainedReplies::CDispatch dispatch{ *recipient.pending_replies, 1u };
        MV_ASSERT(dispatch);
        router.close(request, slot, recipient);
    }

    void request(const ServiceRequest& request, const std::int32_t slot, host::SClientRecord& recipient)
    {
        host::CRetainedReplies::CDispatch dispatch{ *recipient.pending_replies, 2u };
        MV_ASSERT(dispatch);
        router.request(request, slot, recipient);
    }

    void register_notification(host::SClientRecord& recipient, const RegisterServiceNotification& request,
        const std::int32_t slot)
    {
        host::CRetainedReplies::CDispatch dispatch{ *recipient.pending_replies, 1u };
        MV_ASSERT(dispatch);
        router.register_notification(recipient, request, slot);
    }

    void progress()
    {
        router.progress();
        // Controlled transport drain: each retained borrow can publish closing
        // and quiescence. This is not the production Host scheduling policy.
        for (host::SClientRecord* const endpoint : { &client, &replacement, &provider })
        {
            for (std::uint32_t count = 0u; count < (host::CServiceBorrows::k_capacity << 1u); ++count)
            {
                if (!endpoint->output_ready()) break;
                const bool borrow = router.borrow_output_ready(*endpoint);
                if (borrow) router.retry_borrow_output(*endpoint);
                const bool operation = endpoint->output_ready() && router.output_ready(*endpoint);
                if (operation) router.retry_output(*endpoint);
                if (!borrow && !operation) break;
            }
        }
        router.progress();
    }

    SServiceBorrowOffer offer() const
    {
        return { route, { 1u }, { &descriptor, sizeof(descriptor), 1u } };
    }

    ServiceReply result() const
    {
        ServiceReply reply;
        reply.route = route;
        reply.request.value = 1u;
        reply.opcode = 1u;
        reply.status = EServiceStatus::success;
        return reply;
    }

    void observe(TTestContext& ctx)
    {
        for (std::uint32_t index = 0u; index < client.pending(); ++index)
        {
            ServiceBorrowControl control;
            ServiceReply reply;
            const threading::CErasedPodMsg& message = client.received(index);
            if (message.copy_payload_to(control)) TEST_EXPECT(ctx, consumer.observe(control));
            else TEST_EXPECT(ctx, (message.copy_payload_to(reply) && consumer.observe(reply)));
        }
        client.discard(client.pending());
    }

    EServiceQuiescence proof() const
    {
        for (std::uint32_t index = 0u; index < provider.pending(); ++index)
        {
            ServiceBorrowControl control;
            if (provider.received(index).copy_payload_to(control) &&
                control.control == EServiceBorrowControl::consumer_quiescent) return control.quiescence;
        }
        return EServiceQuiescence::none;
    }

    void prepare(TTestContext& ctx)
    {
        TEST_EXPECT(ctx, router.prepare_borrow(provider, offer(), token) == EServiceStatus::success);
        TEST_EXPECT(ctx, token.value != 0u);
    }

    void publish(TTestContext& ctx)
    {
        progress();
        observe(ctx);
        TEST_EXPECT(ctx, consumer.view(token).descriptor == &descriptor);
    }

    void finish(TTestContext& ctx)
    {
        TEST_EXPECT(ctx, router.finish_borrow_retirement(provider, token) == EServiceStatus::success);
        TEST_EXPECT(ctx, router.finish_borrow_retirement(provider, token) == EServiceStatus::success);
        progress();
        observe(ctx);
        TEST_EXPECT(ctx, consumer.retired(token));
        TEST_EXPECT(ctx, consumer.forget(route, { 1u }));
        provider.discard(provider.pending());
    }
};

void independent_lifetime(TTestContext& ctx)
{
    SFixture f{ ctx };
    f.submit(ctx);
    SServiceBorrow invalid{ 9u };
    TEST_EXPECT(ctx, f.router.prepare_borrow(f.replacement, f.offer(), invalid) == EServiceStatus::stale && invalid.value == 0u);
    auto bad = f.offer();
    bad.view.descriptor = nullptr;
    TEST_EXPECT(ctx, f.router.prepare_borrow(f.provider, bad, invalid) == EServiceStatus::invalid_request);
    f.prepare(ctx);
    TEST_EXPECT(ctx, f.router.prepare_borrow(f.provider, f.offer(), invalid) == EServiceStatus::invalid_request);
    TEST_EXPECT(ctx, f.router.finish_borrow_retirement(f.provider, f.token) == EServiceStatus::busy);
    TEST_EXPECT(ctx, f.router.complete(f.provider, f.result()) == EServiceStatus::success);
    f.progress();
    TEST_EXPECT(ctx, (f.client.pending() == 2u));
    f.publish(ctx);
    TEST_EXPECT(ctx, f.client.replies_idle() && !f.consumer.forget(f.route, { 1u }));
    TEST_EXPECT(ctx, f.client.reserve_replies(1u));
    f.close({ f.route, { 2u } }, 7, f.client);
    ServiceReply reply;
    TEST_EXPECT(ctx, f.client.received(0).copy_payload_to(reply) && reply.status == EServiceStatus::busy);
    f.client.discard(1u);
    f.router.release_borrow(f.replacement, { f.route, f.token });
    f.router.quiesce_borrow(f.replacement, { f.route, f.token });
    f.progress();
    TEST_EXPECT(ctx, f.provider.pending() == 0u && !f.router.provider_borrows_retired(f.provider));
    ReleaseServiceBorrow release;
    TEST_EXPECT(ctx, f.consumer.release(f.token, release));
    f.router.release_borrow(f.client, release);
    f.progress();
    f.observe(ctx);
    TEST_EXPECT(ctx, f.consumer.view(f.token).descriptor == nullptr && f.proof() == EServiceQuiescence::none);
    ServiceBorrowQuiescent quiescent;
    TEST_EXPECT(ctx, f.consumer.quiesce(f.token, quiescent));
    f.router.quiesce_borrow(f.client, quiescent);
    f.progress();
    TEST_EXPECT(ctx, f.proof() == EServiceQuiescence::relinquished);
    TEST_EXPECT(ctx, f.router.finish_borrow_retirement(f.replacement, f.token) == EServiceStatus::stale);
    f.finish(ctx);
    TEST_EXPECT(ctx, f.router.provider_borrows_retired(f.provider));
    TEST_EXPECT(ctx, f.client.reserve_replies(1u));
    f.close({ f.route, { 3u } }, 8, f.client);
    TEST_EXPECT(ctx, f.client.received(0).copy_payload_to(reply) && reply.status == EServiceStatus::success);
    TEST_EXPECT(ctx, f.router.client_idle(f.client) && !f.router.failed());
    TEST_EXPECT(ctx, f.router.finish_borrow_retirement(f.provider, f.token) == EServiceStatus::stale);
}

void cancellation_before_publication(TTestContext& ctx)
{
    SFixture f{ ctx };
    f.submit(ctx);
    f.prepare(ctx);
    CancelServiceRequest cancel;
    TEST_EXPECT(ctx, f.consumer.cancel(f.route, { 1u }, cancel));
    f.router.cancel_request(f.client, cancel);
    f.progress();
    f.observe(ctx);
    TEST_EXPECT(ctx, f.consumer.view(f.token).descriptor == nullptr && f.client.replies_idle());
    TEST_EXPECT(ctx, f.proof() == EServiceQuiescence::never_published);
    TEST_EXPECT(ctx, !f.router.client_idle(f.client));
    SServiceBorrow late;
    TEST_EXPECT(ctx, f.router.prepare_borrow(f.provider, f.offer(), late) == EServiceStatus::closing);
    TEST_EXPECT(ctx, f.router.finish_borrow_retirement(f.provider, f.token) == EServiceStatus::success);
    f.progress();
    f.observe(ctx);
    TEST_EXPECT(ctx, !f.router.client_idle(f.client)); //  Provider work still owes completion.
    TEST_EXPECT(ctx, f.router.complete(f.provider, f.result()) == EServiceStatus::success);
    f.progress();
    TEST_EXPECT(ctx, f.client.pending() == 0u); //  Exactly one terminal result.
    TEST_EXPECT(ctx, f.consumer.forget(f.route, { 1u }));
    TEST_EXPECT(ctx, !f.router.failed());
}

void closing_follows_prepared(TTestContext& ctx)
{
    SFixture f{ ctx };
    f.submit(ctx);
    f.prepare(ctx);
    f.progress(); //  Prepared is queued but the consumer has not read it.
    TEST_EXPECT(ctx, f.router.begin_borrow_retirement(f.provider, f.token) == EServiceStatus::success);
    f.progress();
    ServiceReply prepared;
    TEST_EXPECT(ctx, (f.client.received(0u).copy_payload_to(prepared) &&
        (prepared.notice == EServiceNotice::prepared) && f.consumer.observe(prepared)));
    TEST_EXPECT(ctx, (f.consumer.view(f.token).descriptor == &f.descriptor));
    ServiceBorrowControl closing;
    TEST_EXPECT(ctx, (f.client.received(1u).copy_payload_to(closing) && f.consumer.observe(closing)));
    f.client.discard(2u);
    ServiceBorrowQuiescent quiescent;
    TEST_EXPECT(ctx, f.router.complete(f.provider, f.result()) == EServiceStatus::success);
    f.progress();
    f.observe(ctx); // Completion follows the already consumed closing control.
    TEST_EXPECT(ctx, f.consumer.view(f.token).descriptor == nullptr);
    TEST_EXPECT(ctx, f.consumer.quiesce(f.token, quiescent));
    f.router.quiesce_borrow(f.client, quiescent);
    f.progress();
    f.finish(ctx);
}

void saturated_cleanup_and_terminal_proof(TTestContext& ctx)
{
    SFixture f{ ctx };
    f.submit(ctx);
    f.prepare(ctx);
    f.publish(ctx);
    TEST_EXPECT(ctx, f.router.complete(f.provider, f.result()) == EServiceStatus::success);
    f.progress();
    f.observe(ctx);
    while (f.provider.post(threading::make_pod_message(-1, ServiceBorrowControl{}))) {}
    TEST_EXPECT(ctx, f.router.begin_borrow_retirement(f.provider, f.token) == EServiceStatus::success);
    f.client.phase = host::EClientPhase::stopped;
    f.client.incoming_drained = true;
    f.router.retire_client(f.client);
    f.progress();
    TEST_EXPECT(ctx, f.router.finish_borrow_retirement(f.provider, f.token) == EServiceStatus::busy);
    f.provider.discard(f.provider.pending());
    f.progress();
    TEST_EXPECT(ctx, f.proof() == EServiceQuiescence::none); //  Terminal was not observed before draining.
    f.client.terminal_before_drain = true;
    f.router.retire_client(f.client);
    f.progress();
    TEST_EXPECT(ctx, f.proof() == EServiceQuiescence::execution_ended);
    //  A provider can retain native obligations even after CPU readers end.
    TEST_EXPECT(ctx, !f.router.client_idle(f.client) && !f.router.provider_borrows_retired(f.provider));
    TEST_EXPECT(ctx, f.router.finish_borrow_retirement(f.provider, f.token) == EServiceStatus::success);
    f.progress();
    TEST_EXPECT(ctx, f.router.client_idle(f.client) && f.router.provider_borrows_retired(f.provider));
    TEST_EXPECT(ctx, f.replacement.pending() == 0u && f.replacement.pending() == 0u);
}

void unpublished_borrow_cancellation(TTestContext& ctx)
{
    SFixture f{ ctx };
    f.submit(ctx);
    f.prepare(ctx);
    //  Cancel before Host publishes the prepared view to the consumer.
    f.router.cancel_request(f.client, { f.route, { 1u } });
    f.progress();
    TEST_EXPECT(ctx, (f.proof() == EServiceQuiescence::never_published));
    TEST_EXPECT(ctx, (f.router.finish_borrow_retirement(f.provider, f.token) == EServiceStatus::success));
    TEST_EXPECT(ctx, (f.router.complete(f.provider, f.result()) == EServiceStatus::success));
    f.progress();
    TEST_EXPECT(ctx, (f.router.provider_borrows_retired(f.provider) && f.client.replies_idle() && !f.router.failed()));
}

void cancellation_and_completion_precedence(TTestContext& ctx)
{
    CServiceBorrowClient pending;
    CancelServiceRequest cancel;
    TEST_EXPECT(ctx, pending.begin({ 900u }, { 1u }, 1u));
    TEST_EXPECT(ctx, !pending.cancel({ 900u }, { 1u }, cancel));
    TEST_EXPECT(ctx, pending.abandon_unsubmitted({ 900u }, { 1u }));
    SFixture f{ ctx };
    f.submit(ctx);
    TEST_EXPECT(ctx, !f.consumer.abandon_unsubmitted(f.route, { 1u }));
    f.router.cancel_request(f.replacement, { f.route, { 1u } });
    TEST_EXPECT(ctx, f.router.complete(f.provider, f.result()) == EServiceStatus::success);
    f.router.cancel_request(f.client, { f.route, { 1u } });
    f.progress();
    ServiceReply reply;
    TEST_EXPECT(ctx, f.client.received(0).copy_payload_to(reply) && reply.status == EServiceStatus::success);
    TEST_EXPECT(ctx, f.provider.pending() == 0u);
    f.observe(ctx);
    TEST_EXPECT(ctx, f.consumer.forget(f.route, { 1u }));
}

void separate_consumers(TTestContext& ctx)
{
    SFixture f{ ctx };
    f.submit(ctx);
    f.prepare(ctx);
    f.publish(ctx);
    TEST_EXPECT(ctx, f.router.complete(f.provider, f.result()) == EServiceStatus::success);
    f.progress();
    f.observe(ctx);
    const modules::SDeclaredService contract{ { 1u, 1u }, modules::EServiceDispatch::coordinator };
    const host::SServiceProvider advertisement{ &f.provider, &contract, 1u };
    TEST_EXPECT(ctx, f.replacement.reserve_replies(1u));
    f.open({ module_ids::rendering, 1u, 1u, { 1u } }, 9, f.replacement, &advertisement);
    OpenServiceResult opened;
    TEST_EXPECT(ctx, f.replacement.received(0).copy_payload_to(opened));
    f.replacement.discard(1u);
    TEST_EXPECT(ctx, f.replacement.reserve_replies(2u));
    ServiceRequest request;
    request.route = opened.route;
    request.request.value = 1u;
    request.opcode = 1u;
    f.request(request, 10, f.replacement);
    f.replacement.discard(1u);
    SDispatchedCommand command;
    TEST_EXPECT(ctx, tests::receive_commands(f.router, f.provider, &command, 1u) == 1u);
    SServiceBorrow other;
    TEST_EXPECT(ctx, f.router.prepare_borrow(f.provider, { opened.route, { 1u }, f.offer().view }, other) == EServiceStatus::success);
    auto reply = f.result();
    reply.route = opened.route;
    TEST_EXPECT(ctx, f.router.complete(f.provider, reply) == EServiceStatus::success);
    f.progress();
    ServiceReply prepared;
    TEST_EXPECT(ctx, f.replacement.received(0).copy_payload_to(prepared) && prepared.notice == EServiceNotice::prepared);
    SPreparedServiceBorrow view;
    std::memcpy(&view, prepared.payload, sizeof(view));
    TEST_EXPECT(ctx, view.view.descriptor == &f.descriptor && other.value != f.token.value);
    f.replacement.discard(f.replacement.pending());
    ReleaseServiceBorrow release;
    ServiceBorrowQuiescent quiescent;
    TEST_EXPECT(ctx, f.consumer.release(f.token, release) && f.consumer.quiesce(f.token, quiescent));
    f.router.release_borrow(f.client, release);
    f.router.quiesce_borrow(f.client, quiescent);
    f.progress();
    f.finish(ctx);
    TEST_EXPECT(ctx, !f.router.provider_borrows_retired(f.provider) && *static_cast<const unsigned*>(view.view.descriptor) == 42u);
    f.router.quiesce_borrow(f.client, { opened.route, other }); //  Same module ID is not the same consumer.
    TEST_EXPECT(ctx, f.router.begin_borrow_retirement(f.provider, other) == EServiceStatus::success);
    f.progress();
    TEST_EXPECT(ctx, f.router.finish_borrow_retirement(f.provider, other) == EServiceStatus::busy);
    f.router.quiesce_borrow(f.replacement, { opened.route, other });
    f.progress();
    TEST_EXPECT(ctx, f.router.finish_borrow_retirement(f.provider, other) == EServiceStatus::success);
    f.progress();
    TEST_EXPECT(ctx, f.router.provider_borrows_retired(f.provider));
}

void cancelled_completed_borrow(TTestContext& ctx, const bool queued_terminal)
{
    SFixture f{ ctx };
    f.submit(ctx);
    f.prepare(ctx);
    f.publish(ctx);
    TEST_EXPECT(ctx, f.router.complete(f.provider, f.result()) == EServiceStatus::success);
    if (queued_terminal) f.progress(); //  Operation is already gone; borrow remains.
    CancelServiceRequest cancel;
    TEST_EXPECT(ctx, f.consumer.cancel(f.route, { 1u }, cancel));
    f.router.cancel_request(f.replacement, cancel);
    TEST_EXPECT(ctx, f.provider.pending() == 0u);
    f.router.cancel_request(f.client, cancel);
    f.progress();
    bool success = false;
    for (std::uint32_t index = 0u; index < f.client.pending(); ++index)
    {
        ServiceReply reply;
        if (f.client.received(index).copy_payload_to(reply)) success = reply.status == EServiceStatus::success;
    }
    TEST_EXPECT(ctx, success);
    f.observe(ctx);
    TEST_EXPECT(ctx, f.consumer.view(f.token).descriptor == nullptr);
    ServiceBorrowQuiescent quiescent;
    TEST_EXPECT(ctx, f.consumer.quiesce(f.token, quiescent));
    f.router.quiesce_borrow(f.client, quiescent);
    f.progress();
    TEST_EXPECT(ctx, f.proof() == EServiceQuiescence::relinquished);
    f.finish(ctx);
    TEST_EXPECT(ctx, f.client.replies_idle() && f.router.provider_borrows_retired(f.provider) && !f.router.failed());
}

void bounded_long_lived_borrows(TTestContext& ctx)
{
    SFixture f{ ctx };
    SServiceBorrow tokens[host::CServiceBorrows::k_capacity];
    for (std::uint32_t index = 0u; index <= host::CServiceBorrows::k_capacity; ++index)
    {
        const SServiceRequestId id{ index + 1u };
        TEST_EXPECT(ctx, f.client.reserve_replies(2u));
        ServiceRequest request;
        request.route = f.route;
        request.request = id;
        request.opcode = 1u;
        f.request(request, static_cast<std::int32_t>(index), f.client);
        f.client.discard(f.client.pending());
        SDispatchedCommand command;
        TEST_EXPECT(ctx, tests::receive_commands(f.router, f.provider, &command, 1u) == 1u);
        SServiceBorrow token;
        const auto status = f.router.prepare_borrow(f.provider, { f.route, id, f.offer().view }, token);
        TEST_EXPECT(ctx, status == (index < host::CServiceBorrows::k_capacity ? EServiceStatus::success : EServiceStatus::busy));
        if (index < host::CServiceBorrows::k_capacity)
        {
            tokens[index] = token;
            TEST_EXPECT(ctx, token.value > (index == 0u ? 0u : tokens[index - 1u].value));
        }
        auto reply = f.result();
        reply.request = id;
        TEST_EXPECT(ctx, f.router.complete(f.provider, reply) == EServiceStatus::success);
        f.progress();
        f.client.discard(f.client.pending());
    }
    for (const auto token : tokens)
    {
        f.router.release_borrow(f.client, { f.route, token });
        f.router.quiesce_borrow(f.client, { f.route, token });
    }
    //  All retirement notifications share the provider FIFO.
    std::uint32_t finished = 0u;
    for (std::uint32_t turn = 0u; (turn < 512u) && (finished < host::CServiceBorrows::k_capacity); ++turn)
    {
        f.progress();
        for (std::uint32_t index = 0u; index < f.provider.pending(); ++index)
        {
            ServiceBorrowControl control;
            TEST_EXPECT(ctx, f.provider.received(index).copy_payload_to(control));
            if (control.control == EServiceBorrowControl::consumer_quiescent)
            {
                TEST_EXPECT(ctx, f.router.finish_borrow_retirement(f.provider, control.borrow) == EServiceStatus::success);
                ++finished;
            }
        }
        f.provider.discard(f.provider.pending());
        f.client.discard(f.client.pending());
    }
    f.progress();
    TEST_EXPECT(ctx, finished == host::CServiceBorrows::k_capacity && f.router.provider_borrows_retired(f.provider) && f.client.replies_idle());
}

void notification_retirement(TTestContext& ctx, const bool cancel, const bool delayed)
{
    SFixture f{ ctx };
    f.submit(ctx);
    f.prepare(ctx);
    f.publish(ctx);
    RegisterServiceNotification request;
    TEST_EXPECT(ctx, f.consumer.request_notification(f.token, request));
    TEST_EXPECT(ctx, f.consumer.abandon_unsubmitted_notification(f.token));
    TEST_EXPECT(ctx, f.consumer.request_notification(f.token, request));
    TEST_EXPECT(ctx, !f.consumer.request_notification(f.token, request));
    request = { f.route, f.token };
    TEST_EXPECT(ctx, f.client.reserve_replies(1u));
    f.register_notification(f.client, request, 12);
    ServiceNotificationRegistered registered;
    TEST_EXPECT(ctx, f.client.received(0).copy_payload_to(registered) && registered.status == EServiceStatus::success);
    f.client.discard(1u);
    if (!delayed) TEST_EXPECT(ctx, f.consumer.observe(registered));
    TEST_EXPECT(ctx, f.client.reserve_replies(1u));
    f.register_notification(f.client, request, 12);
    ServiceNotificationRegistered repeated;
    TEST_EXPECT(ctx, f.client.received(0).copy_payload_to(repeated) && repeated.registration.value == registered.registration.value);
    f.client.discard(1u);
    TEST_EXPECT(ctx, f.replacement.reserve_replies(1u));
    f.register_notification(f.replacement, request, 12);
    TEST_EXPECT(ctx, f.replacement.received(0).copy_payload_to(repeated) && repeated.status == EServiceStatus::stale);
    f.replacement.discard(1u);
    f.replacement.notifications_pending.store(0u); // A consumed FIFO reply also wakes its endpoint.
    threading::SNotificationEndpoint endpoint;
    TEST_EXPECT(ctx, f.router.bind_borrow_notification(f.replacement, f.token, registered.registration, endpoint) == EServiceStatus::stale);
    TEST_EXPECT(ctx, f.router.bind_borrow_notification(f.provider, f.token, { registered.registration.value + 1u }, endpoint) == EServiceStatus::stale);
    TEST_EXPECT(ctx, f.router.bind_borrow_notification(f.provider, f.token, registered.registration, endpoint) == EServiceStatus::success);
    TEST_EXPECT(ctx, endpoint.signal());
    TEST_EXPECT(ctx, f.client.notifications_pending.exchange(0u, std::memory_order_acq_rel) == 1u);
    TEST_EXPECT(ctx, registered.reader.pending() && f.replacement.notifications_pending.load() == 0u);
    TEST_EXPECT(ctx, endpoint.signal() && f.client.notifications_pending.load() == 0u); //  Coalesced.
    registered.reader.clear_pending();
    TEST_EXPECT(ctx, endpoint.signal() && f.client.notifications_pending.load() == 1u);
    if (cancel)
    {
        CancelServiceRequest cancellation;
        TEST_EXPECT(ctx, f.consumer.cancel(f.route, { 1u }, cancellation));
        f.router.cancel_request(f.client, cancellation);
    }
    else
    {
        ReleaseServiceBorrow release;
        TEST_EXPECT(ctx, f.consumer.release(f.token, release));
        f.router.release_borrow(f.client, release);
    }
    TEST_EXPECT(ctx, !f.consumer.notification(f.token).is_valid());
    TEST_EXPECT(ctx, !f.consumer.request_notification(f.token, request));
    TEST_EXPECT(ctx, f.client.reserve_replies(1u));
    f.register_notification(f.client, { f.route, f.token }, 12);
    TEST_EXPECT(ctx, f.client.received(0).copy_payload_to(repeated) && repeated.status == EServiceStatus::closing);
    f.client.discard(1u);
    threading::SNotificationEndpoint rejected;
    TEST_EXPECT(ctx, f.router.bind_borrow_notification(f.provider, f.token, registered.registration, rejected) == EServiceStatus::closing);
    TEST_EXPECT(ctx, !rejected.is_valid());
    ServiceBorrowQuiescent quiescent;
    TEST_EXPECT(ctx, f.consumer.quiesce(f.token, quiescent));
    f.router.quiesce_borrow(f.client, quiescent);
    f.progress();
    TEST_EXPECT(ctx, endpoint.signal()); //  Consumer quiescence does not revoke a live publisher.
    TEST_EXPECT(ctx, f.router.complete(f.provider, f.result()) == EServiceStatus::success);
    TEST_EXPECT(ctx, f.router.finish_borrow_retirement(f.provider, f.token) == EServiceStatus::success);
    f.progress();
    f.observe(ctx);
    TEST_EXPECT(ctx, f.consumer.retired(f.token));
    if (delayed)
    {
        TEST_EXPECT(ctx, !f.consumer.forget(f.route, { 1u }));
        //  The record has been erased; observing this expired handle must not read it.
        TEST_EXPECT(ctx, f.consumer.observe(registered));
        TEST_EXPECT(ctx, !f.consumer.notification(f.token).is_valid() && !f.consumer.registration(f.token).value);
    }
    TEST_EXPECT(ctx, f.consumer.forget(f.route, { 1u }));
    TEST_EXPECT(ctx, f.replacement.notifications_pending.load() == 0u);
}

}   //  namespace

void run_service_borrow_tests(tests::TTestContext& ctx)
{
    independent_lifetime(ctx);
    cancellation_before_publication(ctx);
    closing_follows_prepared(ctx);
    saturated_cleanup_and_terminal_proof(ctx);
    unpublished_borrow_cancellation(ctx);
    cancellation_and_completion_precedence(ctx);
    separate_consumers(ctx);
    cancelled_completed_borrow(ctx, false);
    cancelled_completed_borrow(ctx, true);
    bounded_long_lived_borrows(ctx);
    notification_retirement(ctx, false, false);
    notification_retirement(ctx, true, false);
    notification_retirement(ctx, false, true);
    notification_retirement(ctx, true, true);
}
