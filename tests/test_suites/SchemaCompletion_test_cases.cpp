
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    SchemaCompletion_test_cases.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    30 Nov 26
//
//  Native conditioning boundaries, retained results and failure settlement.

#include "tests/test_suites/SchemaCompletion_test_cases.hpp"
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

void run_facility_case(tests::TTestContext& ctx, host::CAssetService& assets, const SchemaProcessResult& source,
    const platform::system::CPerfCountConversion& conversion, const char* const name, const SchemaProcessResult* const replacement);

namespace
{
using tests::TTestContext;
using Status = ESchemaProcessStatus;
using Output = schema::ESchemaOutput;
using Clock = std::chrono::steady_clock;

void require(TTestContext& ctx, const bool condition, const char* const description)
{
    ctx.expect(condition, description, __LINE__, __FILE__);
    if (!condition)
    {
        std::cerr << "SchemaCompletion unsafe teardown avoided: " << description << std::endl;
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
        if (conditioning && self.fail_conditioning)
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
    void arm_failure()
    {
        const std::lock_guard<std::mutex> guard{ lock };
        fail_conditioning = true;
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
    std::atomic<bool> ready{ false };
    std::atomic<unsigned> received{ 0u }, executed{ 0u }, execute_until{ 0u }, publish_until{ 0u };
    std::atomic<unsigned> probe_requested{ 0u }, probe_observed{ 0u };
    const void* output_bytes{}; // Published by the executed handshake.
    std::atomic<unsigned> drop_before{ 0u }, drop_after{ 0u }, reclaimed{ 0u };
    std::atomic<unsigned> drop_observed{ 0u };
    std::atomic<bool> return_allowed{ true };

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
            const unsigned probe = self.probe_requested.load(std::memory_order_acquire);
            threading::CErasedPodMsg message;
            if (!context.read(message))
            {
                self.probe_observed.store(probe, std::memory_order_release);
                std::this_thread::yield();
                continue;
            }
            SchemaProcessWork work;
            if (!message.copy_payload_to(work) || (static_cast<bool>(work.process) == static_cast<bool>(work.reclaim)))
            {
                return 1u;
            }
            if (work.process)
            {
                ++sequence;
                self.received.store(sequence, std::memory_order_release);
                self.probe_observed.store(probe, std::memory_order_release);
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
                SAllocations::conditioning = true;
                work.process->execute();
                SAllocations::conditioning = false;
                self.output_bytes = work.process->output ?
                    static_cast<const CBakedDocumentBlock&>(*work.process->output).buffer_bytes().data() : nullptr;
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
            }
            else
            {
                work.reclaim->deallocate();
                self.reclaimed.fetch_add(1u, std::memory_order_release);
            }
            if (!context.post(threading::make_pod_message(message.query_async_slot(), SchemaProcessDone{ work.reclaim != nullptr })))
            {
                return 2u;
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
    unsigned sequence{};
    bool joined{};
    const void* envelope{};
    static constexpr std::int32_t k_slot = 97;

    SFixture(TTestContext& context, SAllocations& ledger, memory::CMemoryContext& memory)
        : ctx{ context }, allocations{ ledger },
          worker{ { thread_ids::bg_conditioning, module_ids::executable, platform::threading::EThreadPriority::Normal,
              &SWorker::run, &tests::TThreadFixtureState<SWorker>::prepare, &state }, conversion }
    {
        state.memory = &memory;
        require(ctx, conversion.init(), "initialise worker clock");
        require(ctx, service.initialise(), "initialise schema service");
        require(ctx, worker.install_owner_wake(client.owner_wake), "install worker owner wake");
        require(ctx, worker.startup(), "start native conditioning worker");
        require(ctx, await([&] { return state.ready.load(std::memory_order_acquire); }), "native worker readiness handshake");
        require(ctx, service.configure_workers(worker, nullptr), "configure single conditioning worker");
        client.phase = host::EClientPhase::ready;
    }
    void progress()
    {
        service.complete_disposals();
        client.flush_replies();
        if (service.process_output_ready(client)) service.retry_process_output(client);
        if (service.output_ready(client)) service.retry_output(client);
    }
    void drain_worker()
    {
        threading::CErasedPodMsg message;
        while (worker.read(message)) service.complete(message, worker);
    }
    template<typename T>
    T read(const std::int32_t expected_slot)
    {
        threading::CErasedPodMsg message;
        require(ctx, await([&]
        {
            progress();
            return client.channel->read_preamble_pod(message);
        }), "expected schema-service reply arrived");
        T result;
        require(ctx, ((message.query_async_slot() == expected_slot) && message.copy_payload_to(result)),
            "reply type and correlation match");
        return result;
    }
    void no_reply()
    {
        progress();
        threading::CErasedPodMsg message;
        require(ctx, !client.channel->read_preamble_pod(message), "no duplicate or premature reply");
    }
    void enqueue(const Output output, const char* const text, const bool limited = false)
    {
        ++sequence;
        threading::CErasedOwnerMsg message = threading::make_owner_message<SchemaProcessRequest>(k_slot);
        SchemaProcessRequest* const request = message.owner().payload<SchemaProcessRequest>();
        require(ctx, (request != nullptr), "allocate process request");
        envelope = request;
        request->request_id.value = sequence;
        request->input_count = 1u;
        request->output_kind = output;
        request->inputs.slots[0].kind = ESchemaInput::owned_document;
        require(ctx, tests::parse_document(text, request->inputs.slots[0].document), "parse owned process input");
        if (limited) request->limits.work_credits = 0u;
        {
            host::CRetainedReplies::CDispatch dispatch{ *client.pending_replies, 2u };
            require(ctx, (dispatch && client.reserve_replies(2u)), "reserve acceptance and terminal credits");
            service.request_process(message, client, false, false);
        }
        require(ctx, !message.has_owner(), "service consumes request envelope");
    }
    void accepted()
    {
        const SchemaProcessAccepted accepted = read<SchemaProcessAccepted>(k_slot);
        require(ctx, ((accepted.request_id.value == sequence) && (accepted.contract_version == 1u)),
            "exact acceptance identity and version");
        require(ctx, await([&]
        {
            progress();
            return state.received.load(std::memory_order_acquire) == sequence;
        }), "worker received accepted operation");
        require(ctx, allocations.live(envelope), "received operation retains its envelope");
        require(ctx, (!service.work_idle() && (client.reserved_replies == 1u)), "accepted operation retains terminal obligation");
        no_reply();
    }
    void submit(const Output output, const char* const text, const bool limited = false)
    {
        enqueue(output, text, limited);
        accepted();
    }
    void probe_worker()
    {
        const unsigned probe = state.probe_requested.fetch_add(1u, std::memory_order_acq_rel) + 1u;
        require(ctx, await([&] { return state.probe_observed.load(std::memory_order_acquire) == probe; }),
            "worker observed queue after blocked acceptance retry");
    }
    void fill_output()
    {
        for (unsigned index = 0u; index < 32u; ++index)
        {
            require(ctx, client.post(threading::make_pod_message(-1, AssetReleaseResult{})), "fill actual recipient output channel");
        }
    }
    void drain_fillers()
    {
        threading::CErasedPodMsg message;
        for (unsigned index = 0u; index < 32u; ++index)
        {
            require(ctx, (client.channel->read_preamble_pod(message) && message.is_payload_a<AssetReleaseResult>() &&
                (message.query_async_slot() == -1)), "drain only output fillers");
        }
    }
    void execute()
    {
        state.execute_until.store(sequence, std::memory_order_release);
        require(ctx, await([&] { return state.executed.load(std::memory_order_acquire) == sequence; }),
            "conditioning execution handshake");
        require(ctx, !allocations.live(envelope), "worker destroys envelope before completion");
        no_reply();
    }
    void complete()
    {
        state.publish_until.store(sequence, std::memory_order_release);
        threading::CErasedPodMsg message;
        require(ctx, await([&] { return worker.read(message); }), "worker completion arrived");
        SchemaProcessDone done;
        require(ctx, (message.copy_payload_to(done) && !done.reclaimed), "received processing completion");
        service.complete(message, worker);
    }
    SchemaProcessResult terminal(const Status expected)
    {
        const SchemaProcessResult result = read<SchemaProcessResult>(k_slot);
        require(ctx, ((result.request_id.value == sequence) && (result.contract_version == 1u) && !result.reserved),
            "terminal identity version and reserved fields match");
        require(ctx, (result.status == expected), "terminal status matches targeted outcome");
        if (expected != Status::success)
        {
            // The result is a tagged union: never read success members on failure.
            require(ctx, ((result.output_kind == Output::none) && !result.failure.reserved && result.failure.reason),
                "failure exposes diagnostic and no success output kind");
        }
        no_reply();
        require(ctx, client.replies_idle(), "all accepted reply credits settle exactly once");
        return result;
    }
    void work_idle()
    {
        require(ctx, await([&]
        {
            drain_worker();
            progress();
            return service.work_idle();
        }), "all operation and reclamation work settles");
        no_reply();
        require(ctx, !service.failed(), "service remains healthy");
    }
    void validate_output(const SchemaProcessResult& result, const Output kind)
    {
        require(ctx, ((result.output_kind == kind) && result.success.asset && result.success.acquisition &&
            allocations.live(result.success.descriptor)), "success descriptor and acquisition remain live");
        const SSchemaOutputV1& descriptor = *result.success.descriptor;
        require(ctx, ((descriptor.size == sizeof(descriptor)) && (descriptor.version == 1u) &&
            !descriptor.reserved && (descriptor.kind == kind) && descriptor.bytes.is_ready() &&
            allocations.live(descriptor.bytes.data())), "acquired output backing remains live before reading");
        if (kind == Output::schema_document)
        {
            const CBakedDocument document{ descriptor.bytes.data(), descriptor.bytes.size() };
            require(ctx, document.is_ready(), "schema document output is readable");
            CBakedValueIndex value = document.root();
            for (const char* const name : { "instances", "u32", "answer", "declaration" })
            {
                value = document.object_child(value, CStringView{ name });
            }
            std::uint64_t number{};
            require(ctx, (document.unsigned_integer_value(value, number) && (number == 42u)), "schema document preserves value");
        }
        else
        {
            schema::CBakedDataBlock block;
            schema::SDataBlockDiagnostic error;
            schema::CDataBlockView view;
            schema::SDataOperationDiagnostic diagnostic;
            schema::CDataValueView value;
            CByteConstView bytes;
            require(ctx, (block.attach_asset(result.success.asset, descriptor.bytes, error) && view.bind(block, {}, diagnostic) &&
                view.value(view.find_instance(CStringView{ "u32" }, CStringView{ "answer" }), 0u, value) &&
                view.bytes(value, bytes) && (bytes.size() == sizeof(std::uint32_t))), "runtime output provides typed value");
            std::uint32_t number{};
            std::memcpy(&number, bytes.data(), sizeof(number));
            require(ctx, (number == 42u), "runtime output preserves value");
        }
    }
    void release_acquisition(const CAssetAcquisitionId acquisition)
    {
        {
            host::CRetainedReplies::CDispatch dispatch{ *client.pending_replies, 1u };
            require(ctx, (dispatch && client.reserve_replies(1u)), "reserve acquisition release result");
            service.request_release({ acquisition }, 101, client);
        }
        const AssetReleaseResult released = read<AssetReleaseResult>(101);
        require(ctx, ((released.status == EAssetStatus::success) && (released.acquisition == acquisition)),
            "acquisition release succeeds once");
    }
    void release(const SchemaProcessResult& result)
    {
        require(ctx, allocations.live(result.success.descriptor), "descriptor live before release");
        const void* const bytes = result.success.descriptor->bytes.data();
        release_acquisition(result.success.acquisition);
        {
            host::CRetainedReplies::CDispatch dispatch{ *client.pending_replies, 1u };
            require(ctx, (dispatch && client.reserve_replies(1u)), "reserve disposal result");
            service.request_disposal({ result.success.asset }, 102, client);
        }
        const AssetDisposeResult disposed = read<AssetDisposeResult>(102);
        require(ctx, ((disposed.status == EAssetStatus::success) && (disposed.asset == result.success.asset)), "asset disposal succeeds once");
        work_idle();
        require(ctx, !allocations.live(bytes), "disposed output backing reclaimed before fixture teardown");
    }
    void join()
    {
        require(ctx, await([&] { return worker.execution_ended(); }), "worker returned before failure settlement");
        require(ctx, worker.join_terminated_execution(), "native worker joined before failure settlement");
        joined = true;
        drain_worker();
        threading::CErasedOwnerMsg owner;
        require(ctx, !worker.capture(owner), "joined schema worker has no undrained owning completion");
    }
    void finish()
    {
        work_idle();
        require(ctx, (service.is_idle() && client.replies_idle()), "all acquisitions and replies retired");
        if (!joined)
        {
            worker.request_exit();
            join();
        }
        service.deallocate();
        require(ctx, worker.shutdown(), "release joined worker transports");
    }
};

constexpr char k_document[] = R"({"types":{},"instances":{"u32":{"answer":{"declaration":42}}}})";

SchemaProcessResult success(SFixture& f, const Output kind, const char* const text = k_document)
{
    f.submit(kind, text);
    f.execute();
    f.complete();
    const SchemaProcessResult result = f.terminal(Status::success);
    f.work_idle();
    require(f.ctx, !f.service.is_idle(), "acquired result is distinct from idle operation work");
    f.validate_output(result, kind);
    return result;
}

// Source IDs and allocation markers are deliberately non-owning. No acquired
// view survives setup, and disposal has an independent, unblocked reply channel.
struct SRetainedInputs
{
    SFixture& f;
    tests::SCommonEndpointFixture disposal{ module_ids::executive, 20u, 32u };
    CAssetId assets[3];
    const void* bytes[3]{};
    const unsigned count;

    SRetainedInputs(SFixture& fixture, const unsigned sources) : f{ fixture }, count{ sources }
    {
        disposal.phase = host::EClientPhase::ready;
        for (unsigned i = 0u; i < count; ++i)
        {
            const SchemaProcessResult source = success(f, Output::schema_document,
                R"({"types":{},"instances":{"u32":{"answer":{"declaration":42}}},"data":{}})");
            assets[i] = source.success.asset;
            bytes[i] = source.success.descriptor->bytes.data();
            f.release_acquisition(source.success.acquisition);
            for (unsigned prior = 0u; prior < i; ++prior)
            {
                require(f.ctx, ((assets[i] != assets[prior]) && (bytes[i] != bytes[prior])),
                    "retained inputs have distinct assets and backing allocations");
            }
        }
        f.work_idle();
        require(f.ctx, f.service.is_idle(), "source producers and acquisitions settle before retained admission");
    }
    void enqueue(const Output output, const bool reject)
    {
        ++f.sequence;
        threading::CErasedOwnerMsg message = threading::make_owner_message<SchemaProcessRequest>(SFixture::k_slot);
        SchemaProcessRequest* const request = message.owner().payload<SchemaProcessRequest>();
        require(f.ctx, (request != nullptr), "allocate retained process envelope");
        f.envelope = request;
        request->request_id.value = f.sequence;
        request->output_kind = output;
        request->input_count = reject ? 2u : count;
        for (unsigned i = 0u; i < count; ++i)
        {
            request->inputs.slots[i].kind = ESchemaInput::retained_document;
            request->inputs.slots[i].asset = assets[i];
        }
        if (count == 3u)
        {
            request->operation = schema::ESchemaAssembly::compose_roles;
            request->types_source = 0;
            request->instances_source = 1;
            request->data_source = 2;
        }
        if (reject)
        {
            request->operation = schema::ESchemaAssembly::merge_two;
            request->inputs.slots[1].kind = ESchemaInput::retained_document;
            request->inputs.slots[1].asset = CAssetId{ UINT64_MAX };
        }
        host::CRetainedReplies::CDispatch dispatch{ *f.client.pending_replies, 2u };
        require(f.ctx, (dispatch && f.client.reserve_replies(2u)), "reserve retained acceptance and terminal replies");
        f.service.request_process(message, f.client, false, false);
        require(f.ctx, !message.has_owner(), "service consumes retained process envelope");
    }
    void request_disposals()
    {
        for (unsigned i = 0u; i < count; ++i)
        {
            host::CRetainedReplies::CDispatch dispatch{ *disposal.pending_replies, 1u };
            require(f.ctx, (dispatch && disposal.reserve_replies(1u)), "reserve independent source disposal reply");
            f.service.request_disposal({ assets[i] }, static_cast<std::int32_t>(i), disposal);
        }
    }
    void retained()
    {
        // Progress before checking readiness: deferred worker reclamation alone
        // can keep bytes alive even when a missing pin has allowed disposal.
        f.progress();
        disposal.flush_replies();
        threading::CErasedPodMsg message;
        require(f.ctx, (!f.service.output_ready(disposal) && !disposal.channel->read_preamble_pod(message) &&
            (disposal.reserved_replies == count)), "retained operation keeps every source disposal pending");
        for (unsigned i = 0u; i < count; ++i)
        {
            require(f.ctx, f.allocations.live(bytes[i]), "retained source backing stays live until settlement");
        }
    }
    void collect_disposals(const EAssetStatus expected)
    {
        bool seen[3]{};
        for (unsigned i = 0u; i < count; ++i)
        {
            threading::CErasedPodMsg message;
            require(f.ctx, await([&]
            {
                f.progress();
                disposal.flush_replies();
                if (f.service.output_ready(disposal)) f.service.retry_output(disposal);
                return disposal.channel->read_preamble_pod(message);
            }), "source disposal settles after retained operation");
            const std::int32_t slot = message.query_async_slot();
            AssetDisposeResult result;
            require(f.ctx, ((slot >= 0) && (static_cast<unsigned>(slot) < count) && !seen[slot] &&
                message.copy_payload_to(result) && (result.asset == assets[slot]) && (result.status == expected)),
                "source disposal has exact identity status and no duplicate");
            seen[slot] = true;
        }
        threading::CErasedPodMsg message;
        require(f.ctx, (disposal.replies_idle() && !f.service.output_ready(disposal) &&
            !disposal.channel->read_preamble_pod(message)), "source disposal replies and credits settle exactly once");
    }
    void reclaimed()
    {
        require(f.ctx, await([&]
        {
            f.drain_worker();
            f.progress();
            for (unsigned i = 0u; i < count; ++i)
            {
                if (f.allocations.live(bytes[i])) return false;
            }
            return true;
        }), "all retained source backing reclaimed before fixture teardown");
    }
};

void run_retained_case(SFixture& f, const char* const name)
{
    const bool compose = std::strcmp(name, "retained-compose") == 0;
    const bool runtime = std::strcmp(name, "retained-runtime") == 0;
    const bool acceptance = std::strcmp(name, "retained-acceptance-full") == 0;
    const bool full = std::strcmp(name, "retained-full-output") == 0;
    const bool cancel_before = std::strcmp(name, "retained-cancel-before") == 0;
    const bool cancel_after = std::strcmp(name, "retained-cancel-after") == 0;
    const bool lost_before = std::strcmp(name, "retained-lost-before") == 0;
    const bool lost_after = std::strcmp(name, "retained-lost-after") == 0;
    const bool reject = std::strcmp(name, "retained-rejection") == 0;
    const Output output = runtime ? Output::runtime_data_block : Output::schema_document;
    SRetainedInputs inputs{ f, compose ? 3u : 1u };
    if (acceptance) f.fill_output();
    inputs.enqueue(output, reject);
    if (acceptance)
    {
        inputs.request_disposals();
        for (unsigned retry = 0u; retry < 3u; ++retry) inputs.retained();
        f.probe_worker();
        require(f.ctx, ((f.state.received.load(std::memory_order_acquire) == (f.sequence - 1u)) &&
            (f.client.reserved_replies == 2u) && f.service.process_output_ready(f.client)),
            "retained acceptance pressure protects inputs without worker dispatch");
        f.drain_fillers();
    }
    if (reject)
    {
        require(f.ctx, await([&]
        {
            f.progress();
            return f.state.received.load(std::memory_order_acquire) == f.sequence;
        }), "rejected retained request reaches worker cleanup");
        f.no_reply();
        require(f.ctx, (f.client.reserved_replies == 1u), "partial rejection cancels acceptance credit");
    }
    else
    {
        f.accepted();
    }
    if (!acceptance) inputs.request_disposals();
    if (!reject) inputs.retained();
    if (lost_before || lost_after)
    {
        f.state.return_allowed.store(false, std::memory_order_release);
        if (lost_before)
        {
            f.state.drop_before.store(f.sequence, std::memory_order_release);
            f.state.execute_until.store(f.sequence, std::memory_order_release);
        }
        else
        {
            f.execute();
            f.state.drop_after.store(f.sequence, std::memory_order_release);
            f.state.publish_until.store(f.sequence, std::memory_order_release);
        }
        require(f.ctx, await([&] { return f.state.drop_observed.load(std::memory_order_acquire) == f.sequence; }),
            "retained worker acknowledged missing-completion return gate");
        const void* const private_bytes = lost_after ? f.state.output_bytes : nullptr;
        for (unsigned retry = 0u; retry < 3u; ++retry)
        {
            inputs.retained();
            f.no_reply();
            require(f.ctx, (!f.worker.execution_ended() && !f.service.work_idle() &&
                (f.client.reserved_replies == 1u)), "missing retained completion preserves live worker obligation");
            require(f.ctx, (lost_after ? (private_bytes && f.allocations.live(private_bytes)) : f.allocations.live(f.envelope)),
                "missing retained completion preserves private worker storage");
        }
        f.state.return_allowed.store(true, std::memory_order_release);
        f.join();
        require(f.ctx, ((f.worker.query_state() == threading::EThreadRunState::Failed) &&
            (f.worker.resources().host_to_worker_msgs.readable_count() == 0u)), "retained worker returned failure with no queued work");
        inputs.retained();
        f.fill_output();
        f.service.fail_pending();
        require(f.ctx, !f.allocations.live(f.envelope), "joined retained settlement releases abandoned envelope");
        inputs.collect_disposals(EAssetStatus::delivery_failed);
        // Failed disposal leaves schema output admission closed. The public
        // shutdown path drops its asset record; leaked operation pins must still
        // prevent reclamation, so this does not mask a missing settlement reset.
        f.service.close_schema_outputs();
        inputs.reclaimed();
        require(f.ctx, (f.service.process_output_ready(f.client) && (f.client.reserved_replies == 1u)),
            "joined settlement releases source pins before failed terminal publication");
        f.drain_fillers();
        const SchemaProcessResult result = f.terminal(Status::delivery_failed);
        require(f.ctx, ((result.failure.stage == ESchemaProcessStage::publication) &&
            (result.failure.reason == static_cast<std::uint16_t>(ESchemaAdmissionReason::transport)) &&
            (!private_bytes || !f.allocations.live(private_bytes))),
            "joined retained failure reports transport loss and reclaims private storage");
        f.work_idle();
        const std::size_t releases = f.allocations.releases;
        f.service.fail_pending();
        f.no_reply();
        require(f.ctx, (f.service.is_idle() && (f.allocations.releases == releases)),
            "repeated retained failure settlement neither leaks nor frees twice");
        return;
    }
    if (cancel_before) f.service.cancel_process({ { f.sequence } }, f.client);
    if (!reject) inputs.retained();
    f.execute();
    if (cancel_after) f.service.cancel_process({ { f.sequence } }, f.client);
    if (!reject) inputs.retained();
    if (full) f.fill_output();
    f.complete();
    if (full)
    {
        inputs.collect_disposals(EAssetStatus::success);
        inputs.reclaimed();
        require(f.ctx, (f.service.process_output_ready(f.client) && (f.client.reserved_replies == 1u)),
            "source reclamation precedes blocked retained terminal publication");
        f.drain_fillers();
    }
    const Status expected = reject ? Status::invalid_source :
        ((cancel_before || cancel_after) ? Status::cancelled : Status::success);
    const SchemaProcessResult result = f.terminal(expected);
    if (reject)
    {
        require(f.ctx, ((result.failure.stage == ESchemaProcessStage::admission) && (result.failure.input == 1) &&
            (result.failure.reason == static_cast<std::uint16_t>(ESchemaAdmissionReason::retained_source))),
            "partial retained rejection identifies second source without acceptance");
    }
    if (cancel_before || cancel_after)
    {
        require(f.ctx, ((result.failure.stage == ESchemaProcessStage::publication) &&
            (result.failure.reason == static_cast<std::uint16_t>(ESchemaAdmissionReason::cancellation))),
            "retained cancellation wins over worker outcome");
    }
    if (!full)
    {
        inputs.collect_disposals(EAssetStatus::success);
        inputs.reclaimed();
    }
    if (expected == Status::success)
    {
        f.validate_output(result, output);
        f.release(result);
    }
    else
    {
        f.work_idle();
    }
}

void run_case(SFixture& f, const char* const name)
{
    if (std::strncmp(name, "retained-", 9u) == 0)
    {
        run_retained_case(f, name);
        return;
    }
    if (std::strncmp(name, "facility-", 9u) == 0)
    {
        const SchemaProcessResult source = success(f, Output::schema_document);
        if (std::strcmp(name, "facility-pressure") == 0)
        {
            const SchemaProcessResult runtime = success(f, Output::runtime_data_block);
            run_facility_case(f.ctx, f.service, source, f.conversion, name, &runtime);
            f.release(runtime);
        }
        else if (std::strstr(name, "committed"))
        {
            f.submit(Output::schema_document, R"({"types":{},"instances":{"u32":{"answer":{"declaration":77}}}})");
            f.execute();
            f.complete();
            const SchemaProcessResult second = f.terminal(Status::success);
            run_facility_case(f.ctx, f.service, source, f.conversion, name, &second);
            f.release(second);
        }
        else
        {
            run_facility_case(f.ctx, f.service, source, f.conversion, name, nullptr);
        }
        f.release(source);
        return;
    }
    if (std::strcmp(name, "acceptance-full") == 0)
    {
        f.fill_output();
        f.enqueue(Output::schema_document, k_document);
        const std::size_t attempts = f.allocations.allocation_attempts();
        const std::uint64_t published = f.client.pending_replies->published();
        f.progress();
        f.progress();
        f.probe_worker();
        require(f.ctx, (f.state.received.load(std::memory_order_acquire) == 0u),
            "blocked acceptance does not dispatch conditioning work");
        require(f.ctx, ((f.allocations.allocation_attempts() == attempts) &&
            (f.client.pending_replies->published() == published) && (f.client.reserved_replies == 2u) &&
            f.allocations.live(f.envelope) && f.service.process_output_ready(f.client) && !f.service.work_idle()),
            "busy acceptance retains envelope and both credits without allocation");
        f.drain_fillers();
        f.accepted();
        f.execute();
        f.complete();
        const SchemaProcessResult result = f.terminal(Status::success);
        f.validate_output(result, Output::schema_document);
        f.release(result);
        return;
    }
    const bool departure_before = std::strcmp(name, "departure-before") == 0;
    const bool departure_after = std::strcmp(name, "departure-after") == 0;
    if (departure_before || departure_after)
    {
        f.submit(Output::schema_document, k_document);
        if (departure_after) f.execute();
        tests::SCommonEndpointFixture successor{ f.client.module, (f.client.identity.value + 1u), 32u };
        successor.phase = host::EClientPhase::ready;
        f.client.phase = host::EClientPhase::stopped;
        f.service.release_client_acquisitions(f.client);
        const std::uint64_t published = f.client.pending_replies->published();
        f.no_reply();
        require(f.ctx, (!f.service.client_idle(f.client) && f.service.client_idle(successor) &&
            (f.client.reserved_replies == 1u)), "departure retains pending operation on original identity");
        if (departure_before)
        {
            require(f.ctx, f.allocations.live(f.envelope), "departure preserves envelope borrowed by gated worker");
            f.execute();
        }
        else
        {
            require(f.ctx, f.allocations.live(f.state.output_bytes), "departure preserves produced backing until completion");
        }
        const void* const bytes = f.state.output_bytes;
        f.complete();
        f.work_idle();
        require(f.ctx, (f.client.replies_idle() && f.service.client_idle(f.client) && f.service.is_idle()),
            "departed operation and reply credit retire before fixture teardown");
        require(f.ctx, (f.client.pending_replies->published() == published), "no result published to departed recipient");
        threading::CErasedPodMsg message;
        require(f.ctx, (!successor.channel->read_preamble_pod(message) && successor.replies_idle() &&
            f.service.client_idle(successor)), "successor receives no departed operation or reply");
        require(f.ctx, ((f.state.reclaimed.load(std::memory_order_acquire) == 1u) &&
            (!bytes || !f.allocations.live(bytes))), "departed private output reclaimed once before fixture teardown");
        f.service.detach_client(f.client);
        return;
    }
    const bool document = std::strcmp(name, "document") == 0;
    const bool runtime = std::strcmp(name, "runtime") == 0;
    const bool lost_before = std::strcmp(name, "lost-before") == 0;
    const bool lost_after = std::strcmp(name, "lost-after") == 0;
    if (document || runtime)
    {
        const unsigned reclaimed = f.state.reclaimed.load(std::memory_order_acquire);
        f.release(success(f, document ? Output::schema_document : Output::runtime_data_block));
        require(f.ctx, (f.state.reclaimed.load(std::memory_order_acquire) == (reclaimed + 1u)), "successful backing reclaimed on worker");
        return;
    }
    if (lost_before || lost_after)
    {
        const SchemaProcessResult historical = success(f, Output::schema_document);
        f.submit(Output::schema_document, k_document);
        if (lost_before)
        {
            f.state.drop_before.store(f.sequence, std::memory_order_release);
            f.state.execute_until.store(f.sequence, std::memory_order_release);
        }
        else
        {
            f.execute();
            f.state.drop_after.store(f.sequence, std::memory_order_release);
            f.state.publish_until.store(f.sequence, std::memory_order_release);
        }
        f.join();
        f.no_reply();
        require(f.ctx, !f.service.work_idle(), "missing completion retains operation until joined drain");
        f.service.fail_pending();
        const SchemaProcessResult failed = f.terminal(Status::delivery_failed);
        require(f.ctx, ((failed.failure.stage == ESchemaProcessStage::publication) &&
            (failed.failure.reason == static_cast<std::uint16_t>(ESchemaAdmissionReason::transport))), "missing completion reports transport failure");
        require(f.ctx, !f.allocations.live(f.envelope), "failure settlement releases request envelope");
        f.work_idle();
        f.validate_output(historical, Output::schema_document);
        f.release(historical);
        return;
    }
    const bool invalid = std::strcmp(name, "invalid-schema") == 0;
    const bool limit = std::strcmp(name, "limit") == 0;
    const bool allocation = std::strcmp(name, "allocation") == 0;
    const bool cancel_before = std::strcmp(name, "cancel-before") == 0;
    const bool cancel_after = std::strcmp(name, "cancel-after") == 0;
    const bool full = std::strcmp(name, "full-output") == 0;
    f.submit(Output::schema_document, invalid ? R"({"types":17})" : k_document, limit);
    if (allocation) f.allocations.arm_failure();
    if (cancel_before) f.service.cancel_process({ { f.sequence } }, f.client);
    f.execute();
    if (allocation) require(f.ctx, f.allocations.failure_observed(), "conditioning allocation failure was injected");
    if (cancel_after) f.service.cancel_process({ { f.sequence } }, f.client);
    if (full) f.fill_output();
    f.complete();
    if (full)
    {
        const std::size_t attempts = f.allocations.allocation_attempts();
        const std::uint64_t published = f.client.pending_replies->published();
        f.progress();
        f.progress();
        require(f.ctx, ((f.allocations.allocation_attempts() == attempts) &&
            (f.client.pending_replies->published() == published) && (f.client.reserved_replies == 1u) &&
            f.service.process_output_ready(f.client) && !f.service.work_idle()), "busy terminal output retains result and credit without allocation");
        f.drain_fillers();
        const SchemaProcessResult result = f.terminal(Status::success);
        f.validate_output(result, Output::schema_document);
        f.release(result);
        return;
    }
    const Status expected = invalid ? Status::invalid_schema : (limit ? Status::limit_exceeded :
        (allocation ? Status::allocation_failed : Status::cancelled));
    const SchemaProcessResult result = f.terminal(expected);
    if (cancel_before || cancel_after)
    {
        require(f.ctx, ((result.failure.stage == ESchemaProcessStage::publication) &&
            (result.failure.reason == static_cast<std::uint16_t>(ESchemaAdmissionReason::cancellation))), "cancellation wins over worker outcome");
    }
    else
    {
        require(f.ctx, ((result.failure.stage == ESchemaProcessStage::assembly) ||
            (result.failure.stage == ESchemaProcessStage::encoding)), "conditioning failure identifies processing stage");
        require(f.ctx, (result.failure.input == 0), "conditioning diagnostic identifies input zero");
        if (invalid)
        {
            require(f.ctx, (result.failure.reason == static_cast<std::uint16_t>(schema::ESchemaReason::invalid_source)),
                "invalid schema diagnostic identifies malformed source section");
        }
        if (allocation)
        {
            require(f.ctx, (result.failure.reason == static_cast<std::uint16_t>(schema::ESchemaReason::allocation_failed)),
                "conditioning diagnostic identifies allocation failure");
        }
        if (limit)
        {
            require(f.ctx, ((result.failure.limit == schema::EDataOperationLimit::work_credits) &&
                (result.failure.requested > result.failure.allowed)), "processing budget diagnostic identifies exhausted credits");
        }
    }
    f.work_idle();
    require(f.ctx, (f.state.reclaimed.load(std::memory_order_acquire) == 1u), "private failure output reclaimed once");
}
}   // namespace

int run_schema_completion_tests(const char* const case_name)
{
    bool known = false;
    for (const char* const name : { "document", "runtime", "invalid-schema", "limit", "allocation", "cancel-before",
        "cancel-after", "full-output", "lost-before", "lost-after", "acceptance-full", "departure-before", "departure-after",
        "facility-pressure", "facility-cancel-early", "facility-cancel-admitted", "facility-cancel-committed",
        "facility-exit-early", "facility-exit-admitted", "facility-exit-committed",
        "retained-document", "retained-runtime", "retained-compose", "retained-acceptance-full", "retained-full-output",
        "retained-cancel-before", "retained-cancel-after", "retained-lost-before", "retained-lost-after", "retained-rejection" })
    {
        known |= std::strcmp(case_name, name) == 0;
    }
    if (!known)
    {
        std::cerr << "Unknown schema-completion case: " << case_name << '\n';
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
    return ctx.report("SchemaCompletion");
}
