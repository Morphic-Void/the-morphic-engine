
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    Facility_test_cases.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    02 Dec 26
//
//  Controlled public service and asset transactions with real immutable schema output.

#include "tests/support/endpoint_fixture.hpp"
#include "tests/support/test_context.hpp"
#include "tests/support/test_allocator.hpp"
#include "tests/support/test_scopes.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include <array>
#include <cstring>

namespace
{
using namespace services;

void check(tests::TTestContext& ctx, const bool condition, const char* const label)
{
    ctx.expect(condition, label, __LINE__, __FILE__);
    if (!condition) std::_Exit(1);
}

template<typename F>
void dispatch(tests::TTestContext& ctx, host::SClientRecord& client, const std::uint32_t count, const F& fn)
{
    host::CRetainedReplies::CDispatch turn{ *client.pending_replies, count };
    check(ctx, turn && client.reserve_replies(count), "dispatch has reply storage and credits");
    fn();
}

template<typename T>
T pop(tests::TTestContext& ctx, host::SClientRecord& client, const std::int32_t slot = 1)
{
    threading::CErasedPodMsg message;
    T value;
    check(ctx, client.channel->read_preamble_pod(message) && (message.query_async_slot() == slot) &&
        message.copy_payload_to(value), "correlated output has expected type and slot");
    return value;
}

// Real endpoint channels driven one event at a time. The subprocess fixture
// separately runs provider callbacks and affine destruction on a serviced thread.
struct SPeer
{
    tests::SCommonEndpointFixture coordinator;
    threading::CThreadPackage package;
    modules::CBoundModule binding;
    host::SClientRecord worker;
    modules::SDeclaredService entries[16];
    host::SServiceProvider declaration;

    SPeer(tests::TTestContext& ctx, const module_ids::id_type module, const std::uint64_t id,
        const platform::system::CPerfCountConversion& conversion) noexcept
        : coordinator{ module, id, 32u }, package{ { thread_ids::rendering, module }, conversion },
          worker{ module, (id + 1u), &package, coordinator.instance }, declaration{ &coordinator, entries, 16u }
    {
        worker.owner_wake = coordinator.owner_wake;
        check(ctx, worker.initialise_execution(binding, {}, nullptr, 32u, 2u), "prepare serviced endpoint channel");
        worker.phase = coordinator.phase = host::EClientPhase::ready;
        for (std::uint32_t i = 0u; i < 16u; ++i)
        {
            entries[i] = { { i + 1u, 1u }, modules::EServiceDispatch::registered_facility };
        }
    }
};

struct SFixture
{
    tests::TTestContext& ctx;
    host::CAssetService& assets;
    host::CServiceRouter router;
    SPeer provider;
    tests::SCommonEndpointFixture reader{ module_ids::executive, 501u, 32u };
    SFacilityRegistration token;
    SServiceRoute route;
    CAssetAcquisitionId source;
    std::uint64_t sequence{};

    SFixture(tests::TTestContext& context, host::CAssetService& service, const CAssetId asset,
        const platform::system::CPerfCountConversion& conversion)
        : ctx{ context }, assets{ service }, provider{ ctx, module_ids::rendering, 40u, conversion }
    {
        reader.phase = host::EClientPhase::ready;
        (void)open(EServiceStatus::unavailable);
        provider.declaration.installed = false;
        provider.worker.phase = host::EClientPhase::starting;
        token = reg(provider, 1u, EServiceStatus::success);
        provider.declaration.installed = true;
        (void)open(EServiceStatus::unavailable);
        provider.worker.phase = host::EClientPhase::ready;
        provider.declaration.installed = false;
        (void)open(EServiceStatus::unavailable);
        check(ctx, !router.facility_output_ready(provider.worker), "activation waits for module and worker readiness");
        provider.declaration.installed = true;
        router.retry_facility_output(provider.worker);
        check(ctx, pop<FacilityActivated>(ctx, provider.worker, -1).registration.value == token.value, "worker activation");
        route = open(EServiceStatus::success);
        source = acquire(asset);
    }
    CAssetAcquisitionId acquire(const CAssetId asset)
    {
        dispatch(ctx, provider.worker, 1u, [&] { assets.request_acquire({ asset }, 1, provider.worker); });
        const AssetAcquireResult acquired = pop<AssetAcquireResult>(ctx, provider.worker);
        check(ctx, acquired.status == EAssetStatus::success, "provider acquired immutable source");
        return acquired.acquisition;
    }
    SFacilityRegistration reg(SPeer& peer, const std::uint32_t number, const EServiceStatus expected,
        const schema::ESchemaOutput kind = schema::ESchemaOutput::schema_document)
    {
        FacilityRegisterRequest request;
        request.request = { ++sequence };
        request.contract = { number, 1u };
        request.kind = kind;
        dispatch(ctx, peer.worker, 1u, [&] { router.register_facility(request, 1, peer.worker, &peer.declaration, assets); });
        const auto result = pop<FacilityRegisterResult>(ctx, peer.worker);
        check(ctx, (result.status == expected) && (result.request.value == sequence) &&
            ((result.registration.value != 0u) == (expected == EServiceStatus::success)), "registration admission and identity");
        return result.registration;
    }
    SServiceRoute open(const EServiceStatus expected)
    {
        dispatch(ctx, reader, 1u, [&] { router.open({ provider.worker.module, 1u, 1u, { ++sequence } }, 1, reader, &provider.declaration); });
        const auto result = pop<OpenServiceResult>(ctx, reader);
        check(ctx, result.status == expected, "open honours exact declaration and activation");
        return result.route;
    }
    FacilityPublishResult publish(const std::uint64_t expected, const std::uint64_t operation = 0u,
        const CAssetAcquisitionId acquisition = {}, const modules::SEligibleBudgetAnchor deadline = {})
    {
        threading::CErasedOwnerMsg owner = threading::make_owner_message<FacilityPublishRequest>(1);
        auto* const request = owner.owner().payload<FacilityPublishRequest>();
        check(ctx, request != nullptr, "allocate bounded publication");
        request->request = { ++sequence };
        request->registration = token;
        request->expected_revision = expected;
        request->operation = operation;
        request->source = acquisition ? acquisition : source;
        request->deadline = deadline;
        request->status = { 1u, { static_cast<std::uint8_t>(expected + 1u) } };
        dispatch(ctx, provider.worker, 1u, [&] { router.publish_facility(owner, provider.worker); });
        check(ctx, !owner.has_owner(), "Host retired transferred publication record");
        const auto result = pop<FacilityPublishResult>(ctx, provider.worker);
        check(ctx, (result.request.value == sequence) && (result.registration.value == token.value), "publication echoed identity");
        return result;
    }
    FacilityReadResult read(const EFacilityRead mode = EFacilityRead::current_data)
    {
        FacilityReadRequest request{ { ++sequence }, route, mode };
        dispatch(ctx, reader, 1u, [&] { router.read_facility(request, 1, reader); });
        return pop<FacilityReadResult>(ctx, reader);
    }
    void release(host::SClientRecord& client, const CAssetAcquisitionId acquisition)
    {
        dispatch(ctx, client, 1u, [&] { assets.request_release({ acquisition }, 1, client); });
        check(ctx, pop<AssetReleaseResult>(ctx, client).status == EAssetStatus::success, "release exact acquisition once");
    }
    void close()
    {
        router.stop_provider(provider.worker, true);
        router.progress();
        release(provider.worker, source);
        check(ctx, !router.failed() && router.client_idle(provider.worker) && reader.replies_idle(), "provider operations retired");
    }
    ServiceRequest command(const std::uint16_t flags = k_snapshot_on_success)
    {
        ServiceRequest request{ route, { ++sequence }, 1u, flags };
        dispatch(ctx, reader, 2u, [&] { router.request(request, 1, reader); });
        check(ctx, pop<ServiceReply>(ctx, reader).notice == EServiceNotice::acknowledged, "admitted correlated request");
        return request;
    }
    ServiceReply terminal(const ServiceRequest& request, const EServiceStatus status)
    {
        router.retry_output(reader);
        const ServiceReply result = pop<ServiceReply>(ctx, reader);
        check(ctx, (result.status == status) && (result.request.value == request.request.value) &&
            (result.notice == EServiceNotice::completed), "one selected terminal result");
        return result;
    }
};

void cancellation(SFixture& f, const bool exit, const unsigned boundary, const SchemaProcessResult* const replacement)
{
    const ServiceRequest request = f.command();
    f.router.retry_output(f.provider.worker);
    const ServiceCommand dispatched = pop<ServiceCommand>(f.ctx, f.provider.worker, -1);
    check(f.ctx, dispatched.descriptor && (dispatched.descriptor->command.request.value == request.request.value),
        "accepted provider descriptor survives until settlement");
    std::uint32_t fillers{};
    if (boundary == 2u)
    {
        const auto filler = threading::make_pod_message(-1, ServiceReply{});
        while (f.reader.post(filler))
        {
            ++fillers;
        }
        check(f.ctx, fillers == f.reader.channel->to_module.capacity(), "consumer output blocked before commitment");
        const auto first = f.publish(0u, dispatched.operation);
        check(f.ctx, (first.status == EServiceStatus::success) && (first.completion == EFacilityCompletion::committed), "commit before abandonment");
        f.router.retry_output(f.reader);
        const CAssetAcquisitionId next_source = f.acquire(replacement->success.asset);
        const auto second = f.publish(1u, 0u, next_source);
        f.release(f.provider.worker, next_source);
        check(f.ctx, (second.revision == 2u) && (second.completion == EFacilityCompletion::none), "replace before first terminal delivery");
    }
    if (exit)
    {
        f.reader.stop_requested = true;
        f.router.retire_client(f.reader);
    }
    else
    {
        f.router.cancel_request(f.reader, { request.route, request.request });
    }
    if (boundary != 2u)
    {
        f.router.retry_output(f.provider.worker);
        const auto cancelled = pop<ServiceRequestCancelled>(f.ctx, f.provider.worker, -1);
        check(f.ctx, (cancelled.route.value == request.route.value) && (cancelled.request.value == request.request.value),
            "provider observed abandonment of its exact operation");
        if (exit)
        {
            f.reader.phase = host::EClientPhase::stopped;
            f.router.retry_output(f.reader);
        }
        else
        {
            check(f.ctx, f.terminal(request, EServiceStatus::cancelled).payload_size == 0u, "cancel gives no acquisition");
        }
        if (boundary == 0u)
        {
            // The provider observed cancellation before admitting master work.
            ServiceReply response{ request.route, request.request, request.opcode, EServiceNotice::completed, EServiceStatus::cancelled };
            check(f.ctx, f.router.complete(f.provider.worker, response) == EServiceStatus::success, "no master work after early cancellation");
        }
        else
        {
            const auto result = f.publish(0u, dispatched.operation);
            check(f.ctx, (result.status == EServiceStatus::success) && (result.revision == 1u) &&
                (result.completion == EFacilityCompletion::abandoned), "admitted master publishes after consumer terminal");
        }
        if (!exit)
        {
            const auto state = f.read(EFacilityRead::status_only);
            check(f.ctx, (state.status == EServiceStatus::success) && (state.observation.revision == boundary), "selected master revision");
        }
    }
    else
    {
        for (std::uint32_t i = 0u; i < fillers; ++i)
        {
            (void)pop<ServiceReply>(f.ctx, f.reader, -1);
        }
        if (exit)
        {
            f.reader.phase = host::EClientPhase::stopped;
            f.router.retry_output(f.reader);
            check(f.ctx, f.assets.client_idle(f.reader), "definite non-delivery releases reserved acquisition");
        }
        else
        {
            const ServiceReply result = f.terminal(request, EServiceStatus::success);
            SFacilityGrant grant;
            check(f.ctx, result.payload_size == sizeof(grant), "one acquired completion");
            std::memcpy(&grant, result.payload, sizeof(grant));
            const auto current = f.read();
            check(f.ctx, grant.descriptor && (grant.descriptor->revision == 1u) && (grant.descriptor->status.bytes[0] == 1u) &&
                (current.grant.descriptor->revision == 2u) && (current.grant.descriptor->status.bytes[0] == 2u) &&
                (current.grant.descriptor->bytes.data() == replacement->success.descriptor->bytes.data()) &&
                (grant.descriptor->bytes.data() != current.grant.descriptor->bytes.data()), "frozen earlier completion");
            f.router.cancel_request(f.reader, { request.route, request.request });
            f.release(f.reader, current.grant.acquisition);
            f.reader.phase = host::EClientPhase::stopped;
            f.assets.release_client_acquisitions(f.reader);
            check(f.ctx, !f.assets.client_idle(f.reader) && (grant.descriptor->revision == 1u), "exposed view survives terminal before quiescence");
            f.reader.terminal_before_drain = f.reader.incoming_drained = true;
            f.assets.release_client_acquisitions(f.reader);
            check(f.ctx, f.assets.client_idle(f.reader), "actual quiescence retires abandoned exposed view");
        }
    }
    f.router.progress();
    check(f.ctx, f.reader.replies_idle() && !f.router.output_ready(f.reader) && !f.router.output_ready(f.provider.worker),
        "no duplicate terminal or lost provider obligation");
}

void reject_non_schema_assets(SFixture& f)
{
    for (const bool live : { false, true })
    {
        threading::CErasedOwnerMsg transfer = live ? threading::make_owner_message<LiveAssetTransfer>(1) :
            threading::make_owner_message<RawAssetTransfer>(1);
        if (live)
        {
            LiveAssetTransfer* const request = transfer.owner().payload<LiveAssetTransfer>();
            check(f.ctx, request && request->storage.value.initialise(), "prepare mutable live document");
        }
        else
        {
            RawAssetTransfer* const request = transfer.owner().payload<RawAssetTransfer>();
            check(f.ctx, request && request->storage.value.resize(32u, 32u), "prepare ordinary raw asset");
        }
        dispatch(f.ctx, f.provider.worker, 1u, [&] { f.assets.request(transfer, f.provider.worker); });
        f.assets.retry_output(f.provider.worker);
        const AssetResult stored = pop<AssetResult>(f.ctx, f.provider.worker);
        check(f.ctx, (stored.status == EAssetStatus::success) && stored.asset, "stored non-schema representation");
        if (live)
        {
            dispatch(f.ctx, f.provider.worker, 1u, [&] { f.assets.request_acquire({ stored.asset }, 1, f.provider.worker); });
            const AssetAcquireResult read = pop<AssetAcquireResult>(f.ctx, f.provider.worker);
            check(f.ctx, (read.status == EAssetStatus::invalid_request) && !read.acquisition,
                "mutable document cannot supply an immutable byte acquisition");
        }
        else
        {
            const CAssetAcquisitionId raw = f.acquire(stored.asset);
            check(f.ctx, f.publish(1u, 0u, raw).status == EServiceStatus::unsuitable_asset, "reject ordinary acquired raw bytes");
            f.release(f.provider.worker, raw);
        }
        dispatch(f.ctx, f.provider.worker, 1u, [&] { f.assets.request_disposal({ stored.asset }, 1, f.provider.worker); });
        f.assets.complete_disposals();
        f.assets.retry_output(f.provider.worker);
        check(f.ctx, pop<AssetDisposeResult>(f.ctx, f.provider.worker).status == EAssetStatus::success,
            "dispose rejected source representation");
    }
}

void capacity(SFixture& f, const CAssetAcquisitionId foreign, const platform::system::CPerfCountConversion& conversion,
    const SchemaProcessResult& runtime)
{
    const SFacilityRegistration primary = f.token;
    f.token = f.reg(f.provider, 2u, EServiceStatus::success, schema::ESchemaOutput::runtime_data_block);
    check(f.ctx, f.publish(0u).status == EServiceStatus::unsuitable_asset, "representation check rejects a document as a runtime data block");
    const CAssetAcquisitionId runtime_source = f.acquire(runtime.success.asset);
    const ServiceRequest unrelated = f.command(0u);
    f.router.retry_output(f.provider.worker);
    const ServiceCommand ordinary = pop<ServiceCommand>(f.ctx, f.provider.worker, -1);
    check(f.ctx, f.publish(0u, ordinary.operation, runtime_source).status == EServiceStatus::foreign,
        "another active facility cannot complete this operation");
    check(f.ctx, f.publish(0u, 0u, runtime_source).status == EServiceStatus::success, "publish genuine runtime data");
    const SServiceRoute original = f.route;
    dispatch(f.ctx, f.reader, 1u, [&]
    {
        f.router.open({ f.provider.worker.module, 2u, 1u, { ++f.sequence } }, 1, f.reader, &f.provider.declaration);
    });
    f.route = pop<OpenServiceResult>(f.ctx, f.reader).route;
    const FacilityReadResult runtime_read = f.read();
    const SFacilitySnapshotV1* const snapshot = runtime_read.grant.descriptor;
    check(f.ctx, (runtime_read.status == EServiceStatus::success) && snapshot &&
        (snapshot->kind == schema::ESchemaOutput::runtime_data_block) &&
        (snapshot->bytes.data() == runtime.success.descriptor->bytes.data()) &&
        (snapshot->bytes.size() == runtime.success.descriptor->bytes.size()), "complete aligned runtime backing retained");
    f.release(f.reader, runtime_read.grant.acquisition);
    f.release(f.provider.worker, runtime_source);
    f.route = original;
    dispatch(f.ctx, f.provider.worker, 1u, [&] { f.router.withdraw_facility({ { ++f.sequence }, f.token }, 1, f.provider.worker); });
    f.router.progress();
    f.router.retry_facility_output(f.provider.worker);
    check(f.ctx, pop<FacilityWithdrawResult>(f.ctx, f.provider.worker).status == EServiceStatus::success, "withdraw unpublished registration");
    f.token = primary;
    check(f.ctx, f.publish(0u, ordinary.operation).status == EServiceStatus::invalid_request, "ordinary operation lacks snapshot flag");
    check(f.ctx, f.router.complete(f.provider.worker, { unrelated.route, unrelated.request, unrelated.opcode,
        EServiceNotice::completed, EServiceStatus::success }) == EServiceStatus::success, "ordinary operation retains its own completion");
    (void)f.terminal(unrelated, EServiceStatus::success);
    const ServiceRequest failed = f.command();
    f.router.retry_output(f.provider.worker);
    (void)pop<ServiceCommand>(f.ctx, f.provider.worker, -1);
    ServiceReply failure{ failed.route, failed.request, failed.opcode, EServiceNotice::completed, EServiceStatus::success };
    check(f.ctx, f.router.complete(f.provider.worker, failure) == EServiceStatus::invalid_request, "unacquired success rejected");
    failure.status = EServiceStatus::native_failure;
    check(f.ctx, f.router.complete(f.provider.worker, failure) == EServiceStatus::success, "ordinary failure settles snapshot reservation");
    check(f.ctx, !f.terminal(failed, EServiceStatus::native_failure).payload_size, "failed update grants no acquisition");
    const auto first = f.publish(0u);
    check(f.ctx, (first.status == EServiceStatus::success) && (first.revision == 1u), "initial unsolicited publication");
    reject_non_schema_assets(f);
    tests::TAllocationFailureFixture failure_state;
    failure_state.fail_on = 0u;
    memory::CMemoryAllocator allocator{ &failure_state, &tests::allocate_with_failure, &tests::deallocate_test_memory };
    memory::CMemoryContext memory{ allocator };
    {
        const tests::TMemoryContextScope scope{ &memory };
        const threading::CErasedOwnerMsg rejected = threading::make_owner_message<FacilityPublishRequest>(1);
        check(f.ctx, failure_state.failed && !rejected.has_owner(), "allocation failure leaves no publishable record");
    }
    const FacilityReadResult previous = f.read(EFacilityRead::status_only);
    check(f.ctx, (previous.observation.revision == 1u) && (previous.observation.status.bytes[0] == 1u),
        "allocation failure preserves previous current and status");
    check(f.ctx, f.publish(0u).status == EServiceStatus::revision_conflict, "reject revision conflict");
    check(f.ctx, f.publish(1u, UINT64_MAX).status == EServiceStatus::stale, "reject foreign operation reference");
    check(f.ctx, f.publish(1u, 0u, foreign).status == EServiceStatus::foreign, "reject foreign acquired source");
    check(f.ctx, f.publish(1u, 0u, {}, { 0u, 1u, 0u, 0u }).status == EServiceStatus::invalid_request, "reject malformed deadline");
    modules::CHostRestrictionPublication publication;
    modules::SHostRestrictionSnapshot unrestricted;
    unrestricted.generation = 1u;
    check(f.ctx, publication.publish(unrestricted), "install eligible-time domain");
    f.provider.worker.host_execution.restriction = publication.reader();
    check(f.ctx, f.publish(1u, 0u, {}, { 1u, 0u, 0u, 1u }).status == EServiceStatus::timed_out, "original eligible anchor expired");
    FacilityStatusRequest invalid{ { ++f.sequence }, f.token, 1u, { 0u, { 9u } } };
    dispatch(f.ctx, f.provider.worker, 1u, [&] { f.router.update_status(invalid, 1, f.provider.worker); });
    check(f.ctx, pop<FacilityStatusResult>(f.ctx, f.provider.worker).status == EServiceStatus::invalid_request, "reject nonzero unused status byte");
    invalid.status = {};
    --invalid.layout.size;
    dispatch(f.ctx, f.provider.worker, 1u, [&] { f.router.update_status(invalid, 1, f.provider.worker); });
    check(f.ctx, pop<FacilityStatusResult>(f.ctx, f.provider.worker).status == EServiceStatus::invalid_request, "reject short version-one control");
    ++invalid.layout.size;
    dispatch(f.ctx, f.reader, 1u, [&] { f.router.update_status(invalid, 1, f.reader); });
    check(f.ctx, pop<FacilityStatusResult>(f.ctx, f.reader).status == EServiceStatus::foreign, "reject foreign registration user");
    FacilityRegisterRequest wrong_version{ { ++f.sequence }, { 1u, 2u } };
    dispatch(f.ctx, f.provider.worker, 1u, [&]
    {
        f.router.register_facility(wrong_version, 1, f.provider.worker, &f.provider.declaration, f.assets);
    });
    check(f.ctx, pop<FacilityRegisterResult>(f.ctx, f.provider.worker).status == EServiceStatus::unsupported, "reject undeclared contract version");

    // Hold all 64 exact routes and retire the extra 63 before stressing readers.
    std::array<SServiceRoute, 63> routes;
    for (SServiceRoute& route : routes)
    {
        route = f.open(EServiceStatus::success);
    }
    (void)f.open(EServiceStatus::busy);
    for (const SServiceRoute route : routes)
    {
        dispatch(f.ctx, f.reader, 1u, [&] { f.router.close({ route, { ++f.sequence } }, 1, f.reader); });
        check(f.ctx, pop<ServiceReply>(f.ctx, f.reader).status == EServiceStatus::success, "release independent route");
    }
    std::array<CAssetAcquisitionId, 256> held;
    for (CAssetAcquisitionId& id : held)
    {
        const auto read = f.read();
        check(f.ctx, (read.status == EServiceStatus::success) && read.grant.descriptor && (read.grant.descriptor->revision == 1u),
            "independent acquisition of preserved current revision");
        id = read.grant.acquisition;
    }
    check(f.ctx, f.read().status == EServiceStatus::busy, "reader capacity refuses extra grant");
    (void)f.command();
    check(f.ctx, (pop<ServiceReply>(f.ctx, f.reader).status == EServiceStatus::busy) && !f.router.output_ready(f.provider.worker),
        "reject routed request before dispatch when acquisition capacity exhausted");
    check(f.ctx, f.publish(1u).revision == 2u, "full reader table permits unsolicited replacement");
    check(f.ctx, f.read().status == EServiceStatus::busy, "historical acquisitions count toward the same ceiling");
    for (std::size_t i = 1u; i < held.size(); ++i)
    {
        f.release(f.reader, held[i]);
    }
    const ServiceRequest pending = f.command();
    f.router.retry_output(f.provider.worker);
    const auto dispatched = pop<ServiceCommand>(f.ctx, f.provider.worker, -1);
    check(f.ctx, dispatched.operation && dispatched.descriptor, "retain accepted work across withdrawal");

    const module_ids::id_type others[]{ module_ids::audio, module_ids::conditioning_general, module_ids::executive, module_ids::platform };
    TInstance<SPeer> peers[4];
    for (unsigned i = 0u; i < 4u; ++i)
    {
        check(f.ctx, peers[i].emplace(f.ctx, others[i], (60u + (i << 1u)), conversion), "construct controlled endpoint");
    }
    for (unsigned i = 2u; i <= 16u; ++i)
    {
        (void)f.reg(f.provider, i, EServiceStatus::success);
    }
    for (unsigned p = 0u; p < 3u; ++p)
    {
        for (unsigned i = 1u; i <= 16u; ++i)
        {
            (void)f.reg(*peers[p], i, EServiceStatus::success);
        }
    }
    (void)f.reg(*peers[3], 1u, EServiceStatus::busy);
    while (f.router.facility_output_ready(f.provider.worker))
    {
        f.router.retry_facility_output(f.provider.worker);
        (void)pop<FacilityActivated>(f.ctx, f.provider.worker, -1);
    }
    const auto filler = threading::make_pod_message(-1, ServiceReply{});
    unsigned fillers{};
    while (f.provider.worker.post(filler))
    {
        ++fillers;
    }
    FacilityStatusRequest update{ { ++f.sequence }, f.token, 2u, { 1u, { 9u } } };
    dispatch(f.ctx, f.provider.worker, 1u, [&] { f.router.update_status(update, 1, f.provider.worker); });
    dispatch(f.ctx, f.provider.worker, 1u, [&] { f.router.update_status(update, 1, f.provider.worker); });
    check(f.ctx, f.read(EFacilityRead::status_only).observation.status.bytes[0] == 9u, "status mutation committed before retained result");
    FacilityWithdrawRequest withdraw{ { ++f.sequence }, f.token };
    {
        host::CRetainedReplies& replies = *f.provider.worker.pending_replies;
        host::CRetainedReplies::CDispatch reserved{ replies, 0u, false };
        check(f.ctx, !replies.available(1u) && reserved &&
            f.router.reserved_withdrawal(threading::make_pod_message(1, withdraw), f.provider.worker) &&
            f.provider.worker.reserve_replies(1u), "dedicated withdrawal state with both ring and fallback full");
        f.router.withdraw_facility(withdraw, 1, f.provider.worker);
    }
    f.router.progress();
    (void)f.open(EServiceStatus::unavailable);
    check(f.ctx, f.read().status == EServiceStatus::stale, "old route closed immediately");
    (void)f.reg(*peers[3], 1u, EServiceStatus::busy);
    for (unsigned i = 0u; i < fillers; ++i)
    {
        (void)pop<ServiceReply>(f.ctx, f.provider.worker, -1);
    }
    f.provider.worker.flush_replies();
    check(f.ctx, pop<FacilityStatusResult>(f.ctx, f.provider.worker).status == EServiceStatus::success, "retained mutation success");
    check(f.ctx, pop<FacilityStatusResult>(f.ctx, f.provider.worker).status == EServiceStatus::busy, "second mutation refused until result delivered");
    f.router.retry_output(f.provider.worker);
    check(f.ctx, pop<ServiceRequestCancelled>(f.ctx, f.provider.worker, -1).request.value == pending.request.value, "withdrawal cancels exact operation");
    (void)f.terminal(pending, EServiceStatus::cancelled);
    check(f.ctx, f.publish(2u, dispatched.operation).status == EServiceStatus::stale, "closing registration rejects late publication");
    check(f.ctx, f.router.complete(f.provider.worker, { pending.route, pending.request, pending.opcode,
        EServiceNotice::completed, EServiceStatus::cancelled }) == EServiceStatus::success, "provider settles retained withdrawal obligation");
    // Keep the withdrawal reply blocked across another owner turn after detachment.
    fillers = 0u;
    while (f.provider.worker.post(filler))
    {
        ++fillers;
    }
    f.router.progress();
    check(f.ctx, f.router.facility_output_ready(f.provider.worker) && !f.provider.worker.output_ready(),
        "settled withdrawal ready while output is full");
    f.router.retry_facility_output(f.provider.worker);
    f.router.progress();
    (void)f.reg(*peers[3], 1u, EServiceStatus::busy);
    for (unsigned i = 0u; i < fillers; ++i)
    {
        (void)pop<ServiceReply>(f.ctx, f.provider.worker, -1);
    }
    f.router.retry_facility_output(f.provider.worker);
    const FacilityWithdrawResult withdrawn = pop<FacilityWithdrawResult>(f.ctx, f.provider.worker);
    check(f.ctx, (withdrawn.status == EServiceStatus::success) && (withdrawn.request.value == withdraw.request.value) &&
        (withdrawn.registration.value == f.token.value) && !f.router.facility_output_ready(f.provider.worker),
        "one correlated withdrawal after blocked delivery");
    const auto replacement = f.reg(f.provider, 1u, EServiceStatus::success);
    check(f.ctx, replacement.value != f.token.value, "fresh token after withdrawal");
    check(f.ctx, f.publish(1u).status == EServiceStatus::stale, "late publication cannot replace successor");
    check(f.ctx, f.read().status == EServiceStatus::stale, "old route cannot retarget successor");
    f.route = f.open(EServiceStatus::success);
    check(f.ctx, f.read().status == EServiceStatus::not_ready, "replacement has no current data");
    f.release(f.reader, held[0]);
    for (TInstance<SPeer>& peer : peers)
    {
        f.router.stop_provider(peer->worker, true);
    }
    f.router.progress();
}

}   //  namespace

void run_facility_case(tests::TTestContext& ctx, host::CAssetService& assets, const SchemaProcessResult& source,
    const platform::system::CPerfCountConversion& conversion, const char* const name, const SchemaProcessResult* const replacement)
{
    SFixture fixture{ ctx, assets, source.success.asset, conversion };
    if (std::strcmp(name, "facility-pressure") == 0)
    {
        capacity(fixture, source.success.acquisition, conversion, *replacement);
    }
    else
    {
        const bool exit = std::strstr(name, "exit") != nullptr;
        const unsigned boundary = std::strstr(name, "early") ? 0u : (std::strstr(name, "admitted") ? 1u : 2u);
        cancellation(fixture, exit, boundary, replacement);
    }
    fixture.close();
}
