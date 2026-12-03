
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    SchemaPrepare_test_cases.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    30 Nov 26
//
//  Prepared-schema completion, backpressure and acquired-result retirement.

#include "tests/test_suites/SchemaPrepare_test_cases.hpp"
#include "tests/support/endpoint_fixture.hpp"
#include "tests/support/document_helpers.hpp"
#include "tests/support/thread_helpers.hpp"
#include "tests/support/test_scopes.hpp"
#include "tests/support/test_allocator.hpp"
#include "host/assets/asset_service.hpp"
#include "framework/threading/CThreadContext.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include "schema/data_block_view.hpp"
#include <atomic>
#include <chrono>
#include <cstring>
#include <mutex>
#include <thread>

namespace
{
using tests::TTestContext;
using Status = schema::EPreparationStatus;
using Clock = std::chrono::steady_clock;

void require(TTestContext& ctx, const bool condition, const char* const description)
{
    ctx.expect(condition, description, __LINE__, __FILE__);
    if (!condition)
    {
        std::cerr << "SchemaPrepare unsafe teardown avoided: " << description << std::endl;
        std::_Exit(1);
    }
}

template<typename F>
bool await(F&& condition)
{
    const auto end = Clock::now() + std::chrono::seconds(5);
    while (!condition())
    {
        if (Clock::now() >= end) return false;
        std::this_thread::yield();
    }
    return true;
}

struct SAllocations
{
    struct SRecord { void* pointer{}; std::size_t bytes{}, alignment{}; bool live{}; };
    std::mutex lock;
    SRecord records[4096];
    std::size_t count{}, attempts{}, releases{}, failures{};
    bool fail_conditioning{}, invalid_free{};
    std::size_t conditioning_attempts{}, fail_at{};
    static inline thread_local bool conditioning{};

    ~SAllocations()
    {
        for (std::size_t index = 0u; index < count; ++index)
        {
            (void)tests::deallocate_scalar_test_memory(nullptr, records[index].alignment, records[index].pointer);
        }
    }
    static void* MV_STD_ABI_CALL allocate(void* const cookie, const std::size_t alignment,
        const std::size_t bytes) noexcept
    {
        SAllocations& self = *static_cast<SAllocations*>(cookie);
        const std::lock_guard<std::mutex> guard{ self.lock };
        ++self.attempts;
        if (conditioning) ++self.conditioning_attempts;
        if (conditioning && self.fail_conditioning && (self.conditioning_attempts == self.fail_at))
        {
            self.fail_conditioning = false;
            ++self.failures;
            return nullptr;
        }
        if (self.count == 4096u) return nullptr;
        void* const result = tests::allocate_scalar_test_memory(nullptr, alignment, bytes);
        if (result) self.records[self.count++] = { result, bytes, alignment, true };
        return result;
    }
    static bool MV_STD_ABI_CALL free(void* const cookie, const std::size_t alignment, void* const pointer) noexcept
    {
        if (!pointer) return true;
        SAllocations& self = *static_cast<SAllocations*>(cookie);
        const std::lock_guard<std::mutex> guard{ self.lock };
        for (std::size_t index = 0u; index < self.count; ++index)
        {
            SRecord& record = self.records[index];
            if (record.pointer != pointer) continue;
            if (!record.live || (record.alignment != alignment))
            {
                self.invalid_free = true;
                return false;
            }
            record.live = false;
            ++self.releases;
            return true; // Quarantined until every fixture object and worker is gone.
        }
        self.invalid_free = true;
        return false;
    }
    bool live(const void* const pointer)
    {
        const std::lock_guard<std::mutex> guard{ lock };
        const std::uintptr_t address = reinterpret_cast<std::uintptr_t>(pointer);
        for (std::size_t index = 0u; index < count; ++index)
        {
            const SRecord& record = records[index];
            const std::uintptr_t first = reinterpret_cast<std::uintptr_t>(record.pointer);
            if ((address >= first) && ((address - first) < record.bytes))
            {
                return record.live;
            }
        }
        return false;
    }
    std::size_t allocation_attempts()
    {
        const std::lock_guard<std::mutex> guard{ lock };
        return attempts;
    }
    void arm_failure(const std::size_t ordinal)
    {
        const std::lock_guard<std::mutex> guard{ lock };
        fail_conditioning = true;
        fail_at = conditioning_attempts + ordinal;
    }
    bool failure_observed()
    {
        const std::lock_guard<std::mutex> guard{ lock };
        return (failures == 1u) && !fail_conditioning;
    }
};

struct SWorker
{
    memory::CMemoryContext* memory{};
    SAllocations* allocations{};
    std::atomic<bool> ready{ false };
    std::atomic<bool> pause_reads{ false }, reads_paused{ false };
    std::atomic<unsigned> fillers_received{ 0u };
    std::atomic<unsigned> received{ 0u }, executed{ 0u }, execute_until{ 0u }, publish_until{ 0u };
    std::atomic<unsigned> probe_requested{ 0u }, probe_observed{ 0u }, reclaimed{ 0u };
    std::atomic<unsigned> drop_before{ 0u }, drop_after{ 0u }, drop_observed{ 0u };
    std::atomic<bool> return_allowed{ false };
    const void* payload{}; // Published by the execution handshake; never read after release.
    schema::SPreparationDiagnostic diagnostic{};

    static std::uint32_t abandon(SWorker& self, const unsigned sequence) noexcept
    {
        self.drop_observed.store(sequence, std::memory_order_release);
        while (!self.return_allowed.load(std::memory_order_acquire))
        {
            std::this_thread::yield();
        }
        return 6u;
    }

    static std::uint32_t MV_STD_ABI_CALL run(void* const data) noexcept
    {
        SWorker& self = tests::TThreadFixtureState<SWorker>::get();
        const tests::TMemoryContextScope scope{ self.memory };
        const tests::TModuleIdScope module{ module_ids::executable };
        threading::CThreadContext context{ *static_cast<threading::CThreadResources*>(data) };
        self.ready.store(true, std::memory_order_release);
        unsigned sequence = 0u;
        while (!context.exit_requested())
        {
            if (self.pause_reads.load(std::memory_order_acquire))
            {
                self.reads_paused.store(true, std::memory_order_release);
                while (self.pause_reads.load(std::memory_order_acquire) && !context.exit_requested())
                {
                    std::this_thread::yield();
                }
                self.reads_paused.store(false, std::memory_order_release);
                if (context.exit_requested()) return 0u;
            }
            const unsigned probe = self.probe_requested.load(std::memory_order_acquire);
            threading::CErasedPodMsg message;
            if (!context.read(message))
            {
                self.probe_observed.store(probe, std::memory_order_release);
                std::this_thread::yield();
                continue;
            }
            if (message.is_payload_a<AssetReleaseResult>() && (message.query_async_slot() == -1))
            {
                self.fillers_received.fetch_add(1u, std::memory_order_release);
                continue;
            }
            SchemaConditionWork work;
            if (!message.copy_payload_to(work) || !work.state)
            {
                return 1u;
            }
            ++sequence;
            self.received.store(sequence, std::memory_order_release);
            while ((self.execute_until.load(std::memory_order_acquire) < sequence) && !context.exit_requested())
            {
                self.probe_observed.store(self.probe_requested.load(std::memory_order_acquire), std::memory_order_release);
                std::this_thread::yield();
            }
            if (context.exit_requested()) return 0u;
            if (self.drop_before.load(std::memory_order_acquire) == sequence)
            {
                return abandon(self, sequence);
            }
            if (!self.allocations->live(work.state)) return 2u;
            if (work.retire)
            {
                if (self.payload && !self.allocations->live(self.payload))
                {
                    return 3u;
                }
                work.state->prepared.clear();
                self.reclaimed.fetch_add(1u, std::memory_order_release);
            }
            else
            {
                if (!self.allocations->live(work.state->source.data()))
                {
                    return 4u;
                }
                SAllocations::conditioning = true;
                (void)work.state->prepared.prepare(work.state->source, work.state->request.policy,
                    work.state->request.limits, work.state->diagnostic);
                SAllocations::conditioning = false;
                self.diagnostic = work.state->diagnostic;
                const schema::CPreparedSchemaView view{ work.state->prepared.descriptor() };
                const schema::SPreparedInstance* const instance = view.instance_at(0u);
                self.payload = instance ? instance->bytes.data() : nullptr;
            }
            self.executed.store(sequence, std::memory_order_release);
            while ((self.publish_until.load(std::memory_order_acquire) < sequence) && !context.exit_requested())
            {
                std::this_thread::yield();
            }
            if (context.exit_requested()) return 0u;
            if (self.drop_after.load(std::memory_order_acquire) == sequence)
            {
                return abandon(self, sequence);
            }
            if (!context.post(threading::make_pod_message(message.query_async_slot(), SchemaConditionResult{ work.retire })))
            {
                return 5u;
            }
        }
        return 0u;
    }
};

struct SFixture
{
    TTestContext& ctx;
    SAllocations& allocations;
    platform::system::CPerfCountConversion conversion;
    SWorker state;
    threading::CThreadPackage worker;
    tests::SCommonEndpointFixture client{ module_ids::executive, 19u, 32u };
    host::CAssetService service;
    CAssetId source;
    const void* source_bytes{};
    bool joined{};
    static constexpr std::int32_t k_slot = 97;

    SFixture(TTestContext& context, SAllocations& ledger, memory::CMemoryContext& memory)
        : ctx{ context }, allocations{ ledger },
          worker{ { thread_ids::bg_conditioning, module_ids::executable, platform::threading::EThreadPriority::Normal,
              &SWorker::run, &tests::TThreadFixtureState<SWorker>::prepare, &state }, conversion }
    {
        state.memory = &memory;
        state.allocations = &ledger;
        require(ctx, conversion.init(), "initialise worker clock");
        require(ctx, service.initialise(), "initialise schema service");
        require(ctx, worker.install_owner_wake(client.owner_wake), "install owner wake");
        require(ctx, worker.startup(), "start native conditioning worker");
        require(ctx, await([&] { return state.ready.load(std::memory_order_acquire); }), "worker readiness handshake");
        require(ctx, service.configure_workers(worker, nullptr), "configure conditioning worker");
        client.phase = host::EClientPhase::ready;
    }
    void progress()
    {
        service.complete_disposals();
        client.flush_replies();
        if (service.schema_output_ready(client)) service.retry_schema_output(client);
        if (service.output_ready(client)) service.retry_output(client);
    }
    template<typename T>
    T read(const std::int32_t slot)
    {
        threading::CErasedPodMsg message;
        require(ctx, await([&]
        {
            progress();
            return client.channel->read_preamble_pod(message);
        }), "expected service reply arrived");
        T result;
        require(ctx, ((message.query_async_slot() == slot) && message.copy_payload_to(result)), "reply type and correlation match");
        return result;
    }
    void no_reply()
    {
        progress();
        threading::CErasedPodMsg message;
        require(ctx, !client.channel->read_preamble_pod(message), "no duplicate or premature reply");
    }
    void transfer_source(const char* const text)
    {
        threading::CErasedOwnerMsg message = threading::make_owner_message<RawAssetTransfer>(90);
        RawAssetTransfer* const raw = message.owner().payload<RawAssetTransfer>();
        require(ctx, (raw && raw->storage.value.resize(std::strlen(text), 16u)), "allocate raw source");
        std::memcpy(raw->storage.value.data(), text, std::strlen(text));
        source_bytes = raw->storage.value.data();
        {
            host::CRetainedReplies::CDispatch dispatch{ *client.pending_replies, 1u };
            require(ctx, (dispatch && client.reserve_replies(1u)), "reserve raw transfer reply");
            service.request(message, client);
        }
        const AssetResult transferred = read<AssetResult>(90);
        require(ctx, ((transferred.status == EAssetStatus::success) && transferred.asset), "raw source transferred");
        source = transferred.asset;
    }
    void request_preparation(const bool limited)
    {
        SchemaPrepareRequest request{ source };
        if (limited) request.limits.source_bytes = 1u;
        {
            host::CRetainedReplies::CDispatch dispatch{ *client.pending_replies, 1u };
            require(ctx, (dispatch && client.reserve_replies(1u)), "reserve preparation result");
            service.request_schema(request, k_slot, client);
        }
    }
    void await_preparation()
    {
        require(ctx, await([&] { return state.received.load(std::memory_order_acquire) == 1u; }), "worker received preparation");
        require(ctx, (!service.work_idle() && (client.reserved_replies == 1u)), "pending preparation retains obligation");
        no_reply();
    }
    void submit(const char* const text, const bool limited)
    {
        transfer_source(text);
        request_preparation(limited);
        await_preparation();
    }
    void fill_worker_input()
    {
        state.pause_reads.store(true, std::memory_order_release);
        require(ctx, await([&] { return state.reads_paused.load(std::memory_order_acquire); }), "worker stopped reading before input fill");
        require(ctx, (worker.resources().host_to_worker_msgs.readable_count() == 0u), "worker input starts empty");
        const threading::CErasedPodMsg filler = threading::make_pod_message(-1, AssetReleaseResult{});
        for (unsigned index = 0u; index < threading::k_worker_pod_capacity; ++index)
        {
            require(ctx, (worker.post(filler).status == threading::EEndpointPost::queued), "worker input filler queued");
        }
        require(ctx, ((worker.post(filler).status == threading::EEndpointPost::busy) && !worker.delivery_failed() &&
            (worker.resources().host_to_worker_msgs.readable_count() == threading::k_worker_pod_capacity)),
            "full worker ring rejects without failure or publication");
    }
    void drain_worker_input()
    {
        state.pause_reads.store(false, std::memory_order_release);
        require(ctx, await([&]
        {
            return !state.reads_paused.load(std::memory_order_acquire) &&
                (state.fillers_received.load(std::memory_order_acquire) == threading::k_worker_pod_capacity);
        }), "worker consumed every input filler after release");
        probe_worker();
        require(ctx, (worker.resources().host_to_worker_msgs.readable_count() == 0u), "worker input capacity returned");
    }
    void execute(const unsigned sequence)
    {
        state.execute_until.store(sequence, std::memory_order_release);
        require(ctx, await([&] { return state.executed.load(std::memory_order_acquire) == sequence; }), "worker execution handshake");
    }
    void complete(const unsigned sequence)
    {
        state.publish_until.store(sequence, std::memory_order_release);
        threading::CErasedPodMsg message;
        require(ctx, await([&] { return worker.read(message); }), "worker completion arrived");
        SchemaConditionResult done;
        require(ctx, (message.copy_payload_to(done) && (done.retire == (sequence == 2u))), "completion phase matches");
        service.complete(message, worker);
    }
    void probe_worker()
    {
        const unsigned probe = state.probe_requested.fetch_add(1u, std::memory_order_acq_rel) + 1u;
        require(ctx, await([&] { return state.probe_observed.load(std::memory_order_acquire) == probe; }), "worker acknowledged queue probe");
    }
    void fill_output()
    {
        for (unsigned index = 0u; index < 32u; ++index)
        {
            require(ctx, client.post(threading::make_pod_message(-1, AssetReleaseResult{})), "fill recipient channel");
        }
    }
    void drain_fillers()
    {
        threading::CErasedPodMsg message;
        for (unsigned index = 0u; index < 32u; ++index)
        {
            require(ctx, (client.channel->read_preamble_pod(message) && message.is_payload_a<AssetReleaseResult>() &&
                (message.query_async_slot() == -1)), "drain only channel fillers");
        }
    }
    SchemaPrepareResult terminal(const Status expected)
    {
        const SchemaPrepareResult result = read<SchemaPrepareResult>(k_slot);
        const EAssetStatus outer = (expected == Status::success) ? EAssetStatus::success :
            ((expected == Status::allocation_failed) ? EAssetStatus::allocation_failed : EAssetStatus::conditioning_failed);
        require(ctx, ((result.status == outer) && (result.diagnostic.status == expected)), "terminal status and diagnostic match");
        require(ctx, ((result.diagnostic.stage == state.diagnostic.stage) && (result.diagnostic.reason == state.diagnostic.reason) &&
            (result.diagnostic.line == state.diagnostic.line) && (result.diagnostic.column == state.diagnostic.column)),
            "terminal preserves worker diagnostic");
        if (expected != Status::success)
        {
            require(ctx, (!result.acquisition && !result.descriptor), "failed preparation exposes no acquired view");
        }
        no_reply();
        require(ctx, client.replies_idle(), "terminal reply credit settles exactly once");
        return result;
    }
    void validate(const SchemaPrepareResult& result)
    {
        require(ctx, (result.acquisition && allocations.live(result.descriptor) && allocations.live(state.payload)),
            "acquired descriptor and payload remain live before reading");
        const schema::CPreparedSchemaView view{ result.descriptor };
        require(ctx, (view.is_ready() && (view.instance_count() == 1u)), "prepared schema is readable");
        const schema::SPreparedInstance* const instance = view.instance_at(0u);
        require(ctx, (instance && (instance->bytes.size() == sizeof(std::uint32_t)) && allocations.live(instance->bytes.data())),
            "prepared instance has live typed storage");
        std::uint32_t value{};
        std::memcpy(&value, instance->bytes.data(), sizeof(value));
        require(ctx, (value == 42u), "prepared instance preserves value");
    }
    void release(const SchemaPrepareResult& result)
    {
        {
            host::CRetainedReplies::CDispatch dispatch{ *client.pending_replies, 1u };
            require(ctx, (dispatch && client.reserve_replies(1u)), "reserve release reply");
            service.request_release({ result.acquisition }, 101, client);
        }
        const AssetReleaseResult released = read<AssetReleaseResult>(101);
        require(ctx, ((released.status == EAssetStatus::success) && (released.acquisition == result.acquisition)), "release acknowledged");
        // No descriptor reads after releasing the acquisition.
        no_reply();
    }
    void retire()
    {
        require(ctx, await([&]
        {
            progress();
            return state.received.load(std::memory_order_acquire) == 2u;
        }), "worker received retirement");
        require(ctx, (!service.work_idle() && !service.is_idle() &&
            (!state.payload || allocations.live(state.payload))), "retirement retains storage until worker clears it");
        execute(2u);
        require(ctx, ((state.reclaimed.load(std::memory_order_acquire) == 1u) &&
            (!state.payload || !allocations.live(state.payload))), "worker cleared prepared storage exactly once");
        progress();
        require(ctx, !service.work_idle(), "retirement acknowledgement is still required after clear");
        complete(2u);
        no_reply();
        probe_worker();
        require(ctx, (service.work_idle() && service.is_idle() && client.replies_idle() &&
            (state.received.load(std::memory_order_acquire) == 2u) && !service.failed()), "retirement settles once before teardown");
    }
    void join()
    {
        require(ctx, await([&] { return worker.execution_ended(); }), "worker returned before joined drain");
        require(ctx, worker.join_terminated_execution(), "native worker joined before settlement");
        joined = true;
        threading::CErasedPodMsg message;
        threading::CErasedOwnerMsg owned;
        require(ctx, (!worker.read(message) && !worker.read(owned)), "joined worker output drain is empty");
    }
    void finish()
    {
        require(ctx, (service.is_idle() && client.replies_idle()), "case settled before cleanup");
        // A departed endpoint cannot receive the separate source disposal reply.
        tests::SCommonEndpointFixture cleanup{ module_ids::audio, 31u, 32u };
        cleanup.phase = host::EClientPhase::ready;
        {
            host::CRetainedReplies::CDispatch dispatch{ *cleanup.pending_replies, 1u };
            require(ctx, (dispatch && cleanup.reserve_replies(1u)), "reserve source disposal reply");
            service.request_disposal({ source }, 102, cleanup);
        }
        threading::CErasedPodMsg message;
        require(ctx, await([&]
        {
            service.complete_disposals();
            cleanup.flush_replies();
            if (service.output_ready(cleanup)) service.retry_output(cleanup);
            return cleanup.channel->read_preamble_pod(message);
        }), "source disposal completed");
        AssetDisposeResult disposed;
        require(ctx, (message.copy_payload_to(disposed) && (disposed.status == EAssetStatus::success) &&
            (disposed.asset == source) && cleanup.replies_idle()), "source disposal succeeds");
        if (!joined)
        {
            worker.request_exit();
            join();
        }
        service.deallocate();
        require(ctx, worker.shutdown(), "joined worker transports released");
    }
};

constexpr char k_document[] = R"({"types":{},"instances":{"u32":{"answer":{"declaration":42}}}})";

void run_input_rejection(SFixture& f)
{
    f.transfer_source(k_document);
    f.fill_worker_input();
    // Exceed the four-operation service limit to expose leaked rejected slots.
    for (unsigned attempt = 0u; attempt < 6u; ++attempt)
    {
        const std::uint64_t published = f.client.pending_replies->published();
        f.request_preparation(false);
        const SchemaPrepareResult rejected = f.read<SchemaPrepareResult>(SFixture::k_slot);
        require(f.ctx, ((rejected.status == EAssetStatus::busy) && !rejected.acquisition && !rejected.descriptor),
            "full worker input rejects preparation with busy and no acquired view");
        f.no_reply();
        require(f.ctx, (f.service.is_idle() && f.service.work_idle() && f.service.client_idle(f.client) &&
            f.client.replies_idle() && (f.client.pending_replies->published() == (published + 1u)) &&
            !f.service.failed() && !f.worker.delivery_failed()), "rejected preparation settles once without retained work or failure");
        require(f.ctx, ((f.worker.resources().host_to_worker_msgs.readable_count() == threading::k_worker_pod_capacity) &&
            (f.state.received.load(std::memory_order_acquire) == 0u)), "rejection preserves the full input ring");
    }
    f.drain_worker_input();
    f.progress();
    f.probe_worker();
    require(f.ctx, ((f.state.received.load(std::memory_order_acquire) == 0u) && f.service.is_idle()),
        "capacity return does not dispatch rejected preparation");
    f.no_reply();
    f.request_preparation(false);
    f.await_preparation();
    f.execute(1u);
    f.complete(1u);
    const SchemaPrepareResult result = f.terminal(Status::success);
    f.validate(result);
    f.release(result);
    f.retire();
}

void run_input_retirement(SFixture& f)
{
    f.submit(k_document, false);
    f.execute(1u);
    f.complete(1u);
    const SchemaPrepareResult result = f.terminal(Status::success);
    f.validate(result);
    f.fill_worker_input();
    f.release(result);
    // The acquisition is released: inspect allocation liveness, never its view.
    const std::size_t attempts = f.allocations.allocation_attempts();
    for (unsigned retry = 0u; retry < 3u; ++retry)
    {
        f.progress();
        f.no_reply();
        require(f.ctx, (!f.service.work_idle() && !f.service.is_idle() && !f.service.failed() &&
            !f.worker.delivery_failed() && f.client.replies_idle() && f.allocations.live(f.state.payload) &&
            (f.allocations.allocation_attempts() == attempts) &&
            (f.state.received.load(std::memory_order_acquire) == 1u) &&
            (f.state.reclaimed.load(std::memory_order_acquire) == 0u) &&
            (f.worker.resources().host_to_worker_msgs.readable_count() == threading::k_worker_pod_capacity)),
            "busy retirement retains storage without allocation, publication or terminal failure");
    }
    f.drain_worker_input();
    f.retire();
}

void run_missing_completion(SFixture& f, const bool retirement, const bool after)
{
    f.submit(k_document, false);
    tests::SCommonEndpointFixture disposal{ module_ids::audio, 31u, 32u };
    disposal.phase = host::EClientPhase::ready;
    if (retirement)
    {
        f.execute(1u);
        f.complete(1u);
        const SchemaPrepareResult result = f.terminal(Status::success);
        f.validate(result);
        f.release(result);
        require(f.ctx, await([&]
        {
            f.progress();
            return f.state.received.load(std::memory_order_acquire) == 2u;
        }), "missing-completion worker received retirement");
    }
    else
    {
        host::CRetainedReplies::CDispatch dispatch{ *disposal.pending_replies, 1u };
        require(f.ctx, (dispatch && disposal.reserve_replies(1u)), "reserve deferred source disposal reply");
        f.service.request_disposal({ f.source }, 103, disposal);
    }
    const unsigned sequence = retirement ? 2u : 1u;
    if (after)
    {
        f.execute(sequence);
        f.state.drop_after.store(sequence, std::memory_order_release);
        f.state.publish_until.store(sequence, std::memory_order_release);
    }
    else
    {
        f.state.drop_before.store(sequence, std::memory_order_release);
        f.state.execute_until.store(sequence, std::memory_order_release);
    }
    require(f.ctx, await([&] { return f.state.drop_observed.load(std::memory_order_acquire) == sequence; }),
        "worker acknowledged missing-completion return gate");
    const bool has_payload = retirement || after;
    const bool cleared = retirement && after;
    const void* const payload = has_payload ? f.state.payload : nullptr;
    const void* const source = f.source_bytes;
    const unsigned expected_executed = after ? sequence : (sequence - 1u);
    const unsigned expected_reclaimed = cleared ? 1u : 0u;
    const unsigned expected_credit = retirement ? 0u : 1u;
    const std::uint64_t published = f.client.pending_replies->published();
    const auto retained = [&]
    {
        require(f.ctx, (!f.service.work_idle() && !f.service.is_idle() && !f.service.failed() &&
            (f.state.received.load(std::memory_order_acquire) == sequence) &&
            (f.state.executed.load(std::memory_order_acquire) == expected_executed) &&
            (f.state.reclaimed.load(std::memory_order_acquire) == expected_reclaimed) &&
            (f.client.reserved_replies == expected_credit) &&
            (f.client.pending_replies->published() == published)), "missing completion retains operation and exact reply obligation");
        if (has_payload)
        {
            require(f.ctx, (payload && (f.allocations.live(payload) == !cleared)),
                "missing completion preserves prepared storage until the permitted clear");
        }
        if (!retirement)
        {
            disposal.flush_replies();
            threading::CErasedPodMsg message;
            require(f.ctx, (source && f.allocations.live(source) && (disposal.reserved_replies == 1u) &&
                !f.service.output_ready(disposal) && !disposal.channel->read_preamble_pod(message)),
                "accepted preparation keeps source disposal pending");
        }
    };
    for (unsigned progress = 0u; progress < 3u; ++progress)
    {
        f.no_reply();
        require(f.ctx, !f.worker.execution_ended(), "return gate keeps native worker alive during retention checks");
        retained();
    }
    f.state.return_allowed.store(true, std::memory_order_release);
    f.join();
    require(f.ctx, (f.worker.query_state() == threading::EThreadRunState::Failed), "missing-completion worker returned failure");
    f.no_reply();
    retained();
    f.service.fail_pending();
    if (!retirement)
    {
        (void)f.terminal(Status::invalid_request);
        threading::CErasedPodMsg message;
        require(f.ctx, await([&]
        {
            f.progress();
            disposal.flush_replies();
            if (f.service.output_ready(disposal)) f.service.retry_output(disposal);
            return disposal.channel->read_preamble_pod(message);
        }), "deferred source disposal cancellation arrived");
        AssetDisposeResult canceled;
        require(f.ctx, ((message.query_async_slot() == 103) &&
            message.copy_payload_to(canceled) && (canceled.asset == f.source) &&
            (canceled.status == EAssetStatus::delivery_failed) && disposal.replies_idle()),
            "joined failure cancels deferred source disposal exactly once");
    }
    f.no_reply();
    require(f.ctx, (f.service.is_idle() && f.service.work_idle() && f.client.replies_idle() &&
        (f.client.pending_replies->published() == (published + (retirement ? 0u : 1u))) &&
        (!has_payload || !f.allocations.live(payload)) &&
        (f.state.reclaimed.load(std::memory_order_acquire) == expected_reclaimed) &&
        (f.worker.resources().host_to_worker_msgs.readable_count() == 0u)),
        "joined settlement reclaims abandoned storage without worker dispatch or duplicate reply");
    const std::size_t releases = f.allocations.releases;
    f.service.fail_pending();
    f.no_reply();
    threading::CErasedPodMsg message;
    require(f.ctx, (f.service.is_idle() && f.client.replies_idle() && disposal.replies_idle() &&
        !disposal.channel->read_preamble_pod(message) && (f.allocations.releases == releases) && !f.allocations.invalid_free),
        "repeated joined settlement does not free or publish twice");
}

void run_case(SFixture& f, const char* const name)
{
    const bool lost_before = std::strcmp(name, "lost-before") == 0;
    const bool lost_after = std::strcmp(name, "lost-after") == 0;
    const bool retire_before = std::strcmp(name, "retire-lost-before") == 0;
    const bool retire_after = std::strcmp(name, "retire-lost-after") == 0;
    if (lost_before || lost_after || retire_before || retire_after)
    {
        run_missing_completion(f, (retire_before || retire_after), (lost_after || retire_after));
        return;
    }
    if (std::strcmp(name, "input-rejection") == 0)
    {
        run_input_rejection(f);
        return;
    }
    if (std::strcmp(name, "input-retirement") == 0)
    {
        run_input_retirement(f);
        return;
    }
    const bool invalid = std::strcmp(name, "invalid-schema") == 0;
    const bool limit = std::strcmp(name, "limit") == 0;
    const bool allocation = std::strcmp(name, "allocation") == 0;
    const bool full_failure = std::strcmp(name, "full-failure") == 0;
    const bool full = full_failure || (std::strcmp(name, "full-success") == 0);
    const bool abandonment = std::strcmp(name, "abandonment") == 0;
    const bool before = std::strcmp(name, "departure-before") == 0;
    const bool after = std::strcmp(name, "departure-after") == 0;
    f.submit((invalid || full_failure) ? R"({"types":17})" : k_document, limit);
    if (allocation)
    {
        // Calibrate the final construction allocation using the public owner.
        // Parser allocation failures report invalid_source; this case targets the
        // later indexing failure that promises allocation_failed.
        schema::CPreparedSchema calibration;
        schema::SPreparationDiagnostic diagnostic;
        const std::size_t start = f.allocations.conditioning_attempts;
        SAllocations::conditioning = true;
        const bool prepared = calibration.prepare({ reinterpret_cast<const std::uint8_t*>(k_document),
            (sizeof(k_document) - 1u) }, {}, {}, diagnostic);
        SAllocations::conditioning = false;
        require(f.ctx, prepared, "allocation calibration prepared successfully");
        const std::size_t ordinal = f.allocations.conditioning_attempts - start;
        calibration.clear();
        require(f.ctx, (ordinal > 0u), "calibration observed construction allocations");
        f.allocations.arm_failure(ordinal);
    }
    if (!before) f.execute(1u);
    if (before || after)
    {
        tests::SCommonEndpointFixture successor{ f.client.module, (f.client.identity.value + 1u), 32u };
        successor.phase = host::EClientPhase::ready;
        f.client.phase = host::EClientPhase::stopped;
        f.service.release_client_acquisitions(f.client);
        const std::uint64_t published = f.client.pending_replies->published();
        f.no_reply();
        require(f.ctx, (!f.service.client_idle(f.client) && f.service.client_idle(successor) &&
            (f.client.reserved_replies == 1u)), "departure retains original preparation obligation");
        if (before) f.execute(1u);
        require(f.ctx, f.allocations.live(f.state.payload), "departed output remains live until completion");
        f.complete(1u);
        f.retire();
        require(f.ctx, ((f.client.pending_replies->published() == published) && f.service.client_idle(f.client)),
            "departed endpoint gets no late publication and its obligation settles");
        threading::CErasedPodMsg message;
        require(f.ctx, (!successor.channel->read_preamble_pod(message) && successor.replies_idle() &&
            f.service.client_idle(successor)), "successor receives no old result or operation");
        return;
    }
    if (allocation) require(f.ctx, f.allocations.failure_observed(), "conditioning allocation failure was injected");
    f.no_reply();
    if (full) f.fill_output();
    f.complete(1u);
    if (full)
    {
        const std::size_t attempts = f.allocations.allocation_attempts();
        const std::uint64_t published = f.client.pending_replies->published();
        f.progress();
        f.progress();
        f.probe_worker();
        require(f.ctx, ((f.allocations.allocation_attempts() == attempts) &&
            (f.client.pending_replies->published() == published) && (f.client.reserved_replies == 1u) &&
            f.service.schema_output_ready(f.client) && !f.service.work_idle() &&
            (f.state.received.load(std::memory_order_acquire) == 1u)), "full channel retains result and credit without allocation or retirement");
        f.drain_fillers();
    }
    const Status expected = (invalid || full_failure) ? Status::invalid_schema :
        (limit ? Status::limit_exceeded : (allocation ? Status::allocation_failed : Status::success));
    const SchemaPrepareResult result = f.terminal(expected);
    if (expected == Status::success)
    {
        f.validate(result);
        require(f.ctx, (f.service.work_idle() && !f.service.is_idle()), "acquired result is distinct from outstanding work");
        if (abandonment)
        {
            f.service.release_client_acquisitions(f.client);
            f.progress();
            f.probe_worker();
            require(f.ctx, ((f.state.received.load(std::memory_order_acquire) == 1u) && !f.service.client_idle(f.client)),
                "live client cleanup preserves acquisition without retirement");
            f.validate(result);
            f.client.phase = host::EClientPhase::stopped;
            f.service.release_client_acquisitions(f.client);
        }
        else f.release(result);
    }
    f.retire();
}
}   // namespace

int run_schema_prepare_tests(const char* const case_name)
{
    bool known = false;
    for (const char* const name : { "success", "invalid-schema", "limit", "allocation", "full-success", "full-failure",
        "abandonment", "departure-before", "departure-after", "input-rejection", "input-retirement",
        "lost-before", "lost-after", "retire-lost-before", "retire-lost-after" })
    {
        known |= std::strcmp(case_name, name) == 0;
    }
    if (!known)
    {
        std::cerr << "Unknown schema-prepare case: " << case_name << '\n';
        return 1;
    }
    TTestContext ctx;
    SAllocations ledger;
    memory::CMemoryAllocator allocator{ &ledger, &SAllocations::allocate, &SAllocations::free };
    memory::CMemoryContext memory{ allocator };
    {
        const tests::TMemoryContextScope scope{ &memory };
        SFixture fixture{ ctx, ledger, memory };
        run_case(fixture, case_name);
        fixture.finish();
    }
    require(ctx, memory.is_attribution_empty(), "all fixture attribution released");
    require(ctx, (!ledger.invalid_free && (ledger.count == ledger.releases)), "all fixture allocations released exactly once");
    return ctx.report("SchemaPrepare");
}
