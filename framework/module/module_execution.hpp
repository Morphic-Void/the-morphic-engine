
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    module_execution.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    22 Nov 26
//
//  Versioned execution callbacks and a bound, nonrecursive communication facade.

#pragma once

#include <type_traits>
#include <utility>

#include "framework/module/module_messages.hpp"
#include "framework/module/host_execution_context.hpp"
#include "framework/communications/connection_types.hpp"
#include "framework/threading/messages/CErasedPodMsg.hpp"
#include "framework/threading/messages/CErasedOwnerMsg.hpp"
#include "foundation/memory/memory_view.hpp"
#include "foundation/platform/threading/thread_priority.hpp"
#include "foundation/platform/threading/owner_wait.hpp"

namespace threading { class CBatchClient; }

namespace modules
{

//==============================================================================
//  Execution and submission outcomes
//==============================================================================

enum class EExecutionStatus : std::uint32_t { success, invalid_argument, unsupported_version, failed };

enum class EExecutionStop : std::uint32_t { requested, replacement, shutdown, creation_failure, execution_failure };

enum class EPreparationScope : std::uint32_t { execution, module, global };

enum class EPreparationDisposition : std::uint32_t { no_special_handling, pending, complete };

enum class ESubmission : std::uint32_t
{
    accepted, busy, closed, no_pipe, invalid, transport_failed, published_wake_failed
};

[[nodiscard]] inline bool accepted(const ESubmission status) noexcept
{
    return (status == ESubmission::accepted) || (status == ESubmission::published_wake_failed);
}

//==============================================================================
//  Destinations, child execution and connection requests
//==============================================================================

struct SDestination
{
    enum class EKind : std::uint32_t { host, self, peer, connection };
    EKind kind{ EKind::host };
    system_ids::id_type peer{};
    connections::SToken token; //  Exact connection, or an optional expected peer connection.
};

struct SExecutionV1;

struct SChildExecution
{
    //  Descriptor and context remain live through the correlated creation outcome.
    //  The created execution retains context according to its module's contract.
    const SExecutionV1* descriptor{ nullptr };
    void* context{ nullptr };
    thread_ids::id_type thread{};
    platform::threading::EThreadPriority priority{ platform::threading::EThreadPriority::Normal };
    std::uint32_t designated_service{ 0u };
};

struct SExecutionIntent
{
    enum class EKind : std::uint32_t
    {
        participate, connect, consent, close_connection, connection_quiescent,
        create_child, stop_child, close_provider_admission, stop_module, fail, prepare_child
    };
    EKind kind{ EKind::participate };
    std::int32_t correlation{ -1 };
    connections::SToken connection;
    connections::EStatus decision{ connections::EStatus::rejected };
    system_ids::id_type first{}, second{};
    connections::SBulkConfiguration bulk;
    std::uint32_t connection_version{ 1u };
    services::SClientToken endpoint;
    SChildExecution child;
    std::uint64_t aggregate{};
    connections::EPodAdmission pod_admission{ connections::EPodAdmission::registered_system };
};

struct SConnectionQuery
{
    connections::SToken token;
    system_ids::id_type peer{};
    std::uint32_t active{ 0u }, closing{ 0u };
};

//==============================================================================
//  Host communication callbacks and module access
//==============================================================================

//  The immutable table has Host lifetime; only the cookie is endpoint-specific.
//  Every entry compares cookie with the currently executing context before
//  dereferencing it. A copied stale facade cannot dereference a reclaimed table.
//  This fixed table crosses the DLL-to-Host boundary: modules do not import Host
//  functions, and their Framework code belongs to their own image. Host-internal
//  routing uses ordinary direct calls. This is not registration or discovery.
//  Intents share the outbound facade; they expose no private transport records.
struct SCommunicationV1
{
    ESubmission(MV_STD_ABI_CALL* pod)(void* const, const SDestination&, const threading::CErasedPodMsg&) noexcept{ nullptr };
    ESubmission(MV_STD_ABI_CALL* owner)(void* const, const SDestination&, threading::CErasedOwnerMsg&&) noexcept{ nullptr };
    ESubmission(MV_STD_ABI_CALL* intent)(void* const, const SExecutionIntent&) noexcept{ nullptr };
    SConnectionQuery(MV_STD_ABI_CALL* query)(void* const, const SDestination&) noexcept{ nullptr };
    memory::CMemoryView(MV_STD_ABI_CALL* producer_data)(void* const, const connections::SToken) noexcept{ nullptr };
    connections::EBulkPublish(MV_STD_ABI_CALL* publish_bulk)(void* const, const connections::SToken) noexcept{ nullptr };
    bool(MV_STD_ABI_CALL* acquire_bulk)(void* const, const connections::SToken) noexcept{ nullptr };
    memory::CMemoryConstView(MV_STD_ABI_CALL* consumer_data)(void* const, const connections::SToken) noexcept{ nullptr };
};

class CCommunication
{
public:
    CCommunication() noexcept = default;
    CCommunication(const SCommunicationV1& functions, void* const context) noexcept
        : m_functions{ &functions }, m_context{ context } {}

    [[nodiscard]] ESubmission submit(const SDestination& destination, const threading::CErasedPodMsg& message) const noexcept
    {
        return (m_functions && m_functions->pod) ? m_functions->pod(m_context, destination, message) : ESubmission::invalid;
    }
    [[nodiscard]] ESubmission submit(const SDestination& destination, threading::CErasedOwnerMsg&& message) const noexcept
    {
        return (m_functions && m_functions->owner) ? m_functions->owner(m_context, destination, std::move(message)) : ESubmission::invalid;
    }
    [[nodiscard]] ESubmission submit(const SExecutionIntent& intent) const noexcept
    {
        return (m_functions && m_functions->intent) ? m_functions->intent(m_context, intent) : ESubmission::invalid;
    }
    [[nodiscard]] SConnectionQuery query(const SDestination& destination) const noexcept
    {
        return (m_functions && m_functions->query) ? m_functions->query(m_context, destination) : SConnectionQuery{};
    }
    [[nodiscard]] memory::CMemoryView producer_data(const connections::SToken token) const noexcept
    {
        return (m_functions && m_functions->producer_data) ? m_functions->producer_data(m_context, token) : memory::CMemoryView{};
    }
    [[nodiscard]] connections::EBulkPublish publish_bulk(const connections::SToken token) const noexcept
    {
        return (m_functions && m_functions->publish_bulk) ? m_functions->publish_bulk(m_context, token) : connections::EBulkPublish::inactive;
    }
    [[nodiscard]] bool discard_and_acquire(const connections::SToken token) const noexcept
    {
        return m_functions && m_functions->acquire_bulk && m_functions->acquire_bulk(m_context, token);
    }
    [[nodiscard]] memory::CMemoryConstView consumer_data(const connections::SToken token) const noexcept
    {
        return (m_functions && m_functions->consumer_data) ? m_functions->consumer_data(m_context, token) : memory::CMemoryConstView{};
    }

private:
    const SCommunicationV1* m_functions{ nullptr };
    void* m_context{ nullptr };
};

//==============================================================================
//  Execution context and notifications
//==============================================================================

struct SExecutionContext
{
    std::uint32_t size{ sizeof(SExecutionContext) }, version{ 1u };
    SModuleInstance instance;
    services::SClientToken endpoint;
    system_ids::id_type address{};
    const CCommunication* communication{ nullptr };
    const SHostExecutionContext* execution{ nullptr };
    threading::CBatchClient* batch{ nullptr };
    platform::threading::SWakeEndpoint owner_wake;
    void* creation_context{ nullptr };
    //  Stable through destroy. Register for waiting only, never drain or close.
    alignas(8) platform::threading::SNativeWakeView engine_wake;
};

enum class EExecutionEvent : std::uint32_t
{
    start, stop, service_async, message, participation, connection_offered,
    connection_available, connection_closing, connection_retired, connection_result,
    child_created, child_ready, child_ended, child_retired, child_stop_result, provider_admission_closed, dependency_unavailable,
    admission_closed, prepare_shutdown, preparation_member, membership_settled, child_prepare_result
};

struct SExecutionNotification
{
    connections::SToken connection;
    services::SClientToken first, second;
    system_ids::id_type peer{};
    connections::SBulkConfiguration bulk;
    connections::EStatus connection_status{ connections::EStatus::invalid_request };
    services::EServiceStatus status{ services::EServiceStatus::invalid_request };
    std::uint32_t connection_version{ 1u };
    std::int32_t correlation{ -1 };
    EExecutionStop stop_reason{ EExecutionStop::requested };
    SModuleInstance provider;
    std::uint64_t dependency{};
    EModuleStatus module_status{};
    SModuleInstance instance;
    std::uint64_t preparation{}, aggregate{}, revision{};
    EPreparationScope scope{};
    thread_ids::id_type thread{};
    //  Start beyond the prior notification's tail padding on every supported ABI.
    alignas(std::uint64_t) connections::EPodAdmission pod_admission{ connections::EPodAdmission::registered_system };
};

//==============================================================================
//  Invocation, progress and execution callbacks
//==============================================================================

//  The next authenticated callback receives a source fault once, before
//  changing or replacing the resource. Zero generation means no fault.
struct SNativeWaitFailure
{
    std::uint64_t generation{};
    platform::threading::SOwnerWaitDiagnostic diagnostic;
};

struct SInvocation
{
    std::uint32_t size{ sizeof(SInvocation) }, version{ 1u };
    EExecutionEvent event{ EExecutionEvent::service_async };
    connections::SSource source;
    const threading::CErasedPodMsg* message{ nullptr }; //  Only for event == message; expires on return.
    SExecutionNotification notification;
    std::uint64_t time_budget_ns{ 0u };
    SNativeWaitFailure wait_failure;
};

struct SExecutionProgress
{
    std::uint32_t size{ sizeof(SExecutionProgress) }, version{ 1u };
    std::uint32_t ready{ 0u }; //  Monotonic; never reverses stopping or failure.
    std::uint32_t work_pending{ 0u }; //  Another asynchronous invocation can progress now.
    std::uint32_t direct_input{ 1u };
    std::uint32_t work_complete{ 0u }; //  Domain cleanup complete; not permission to retire resources.
    std::uint32_t stop_requested{ 0u };
    std::uint32_t error_domain{ 0u }, error_code{ 0u };
    std::uint64_t preparation{};
    EPreparationDisposition disposition{};
    std::uint64_t next_wake_ns{ UINT64_MAX }; //  Maximum delay from this callback's return.
    //  Every successful callback renews or withdraws the borrow. New sources
    //  use increasing nonzero generations within one execution, without wrap.
    platform::threading::SOwnerWaitSource native_source;
};

//  Host supplies both layouts before entry. Check the invocation first so
//  an incompatible caller cannot cause a read beyond its progress storage.
[[nodiscard]] inline bool valid_execution_call(const SInvocation* const invocation,
    const SExecutionProgress* const progress) noexcept
{
    return invocation && (invocation->size == sizeof(SInvocation)) && (invocation->version == 1u) &&
        progress && (progress->size == sizeof(SExecutionProgress)) && (progress->version == 1u);
}

inline constexpr char k_execution_symbol_name[]{ "morphic_module_execution_v1" };
inline constexpr std::uint32_t k_execution_native_events = 1u;
inline constexpr std::uint64_t k_asset_message_contract = 1u;

enum class EIdleResult : std::uint32_t
{
    resume,      // One native step, including device-local recovery.
    engine_only, // Side-effect-free decline. The engine may park indefinitely.
    failed       // Aggregate failure. Supply the first native diagnostic.
};

struct SExecutionV1
{
    std::uint32_t size{ sizeof(SExecutionV1) }, version{ 1u }, flags{ 0u };
    //  Framework's TExecutionInstance<T> supplies single-allocation opaque
    //  storage. Its handles must be accessed with get(), not cast to T*.
    //  Handle layout is private to the creating module; Host only carries it.
    EExecutionStatus(MV_STD_ABI_CALL* create)(const SExecutionContext* const, void** const) noexcept{ nullptr };
    //  Success means this invocation supplied valid progress. A failed return
    //  latches a fatal endpoint failure and its progress is not consumed. Later
    //  stop/retirement invocations must return success with valid cleanup progress
    //  when they can do so; this does not recover the module from its latched
    //  failure. Repeating a sticky failed status would hide cleanup completion.
    EExecutionStatus(MV_STD_ABI_CALL* handle)(void* const, const SInvocation* const, SExecutionProgress* const) noexcept{ nullptr };
    //  A failed destroy retains the object and its DLL. Host never invokes it
    //  again or resumes domain callbacks; failure does not reopen execution.
    EExecutionStatus(MV_STD_ABI_CALL* destroy)(void* const) noexcept{ nullptr };
    //  A null callback set selects the Host standard coordinator. Its optional
    //  child descriptor remains immutable through the module binding lifetime.
    const SChildExecution* initial_child{ nullptr };

    std::uint32_t invocation_size{ sizeof(SInvocation) }, progress_size{ sizeof(SExecutionProgress) }, intent_size{ sizeof(SExecutionIntent) };

    //  Starts beyond the entire preceding descriptor, including tail padding.
    //  Check size before this field when the descriptor is module-owned.
    alignas(8) std::uint64_t asset_message_contract{ k_asset_message_contract };

    //  Serviced children only. Absolute awake nanoseconds, no progress or
    //  communication authority. Return to normal dispatch after one step.
    EIdleResult(MV_STD_ABI_CALL* wait)(void* const, const std::uint64_t latest_awake_ns,
        platform::threading::SOwnerWaitDiagnostic* const) noexcept{ nullptr };

    [[nodiscard]] bool is_valid() const noexcept
    {
        if ((size != sizeof(SExecutionV1)) || (version != 1u))
        {
            return false;
        }
        if ((asset_message_contract != k_asset_message_contract) || (invocation_size != sizeof(SInvocation)) ||
            (progress_size != sizeof(SExecutionProgress)) || (intent_size != sizeof(SExecutionIntent)) || ((flags & ~k_execution_native_events) != 0u))
        {
            return false;
        }
        const bool callbacks = create && handle && destroy;
        const bool coordinator = !create && !handle && !destroy && (flags == 0u);
        return (callbacks && !initial_child && (!wait || !flags)) || (coordinator && !wait);
    }
};

using FQueryExecution = EBindingResult(MV_STD_ABI_CALL*)(const std::uint32_t, SExecutionV1* const) noexcept;

static_assert(std::is_standard_layout_v<SExecutionV1> && std::is_trivially_copyable_v<SExecutionV1>);
static_assert(offsetof(SExecutionV1, asset_message_contract) == ((sizeof(void*) == 8u) ? 64u : 40u));
static_assert(offsetof(SExecutionV1, wait) == (offsetof(SExecutionV1, asset_message_contract) + 8u));
static_assert(sizeof(SExecutionV1) == ((sizeof(void*) == 8u) ? 80u : 56u));
static_assert(alignof(SExecutionV1) == 8u);
static_assert(std::is_standard_layout_v<SExecutionContext> && std::is_trivially_copyable_v<SExecutionContext>);
static_assert(offsetof(SExecutionContext, engine_wake) == ((sizeof(void*) == 8u) ? 72u : 56u));
static_assert(sizeof(SExecutionContext) == ((sizeof(void*) == 8u) ? 80u : 64u));
static_assert(std::is_standard_layout_v<SInvocation> && std::is_trivially_copyable_v<SInvocation>);
static_assert(std::is_standard_layout_v<SExecutionProgress> && std::is_trivially_copyable_v<SExecutionProgress>);
static_assert(offsetof(SInvocation, wait_failure) == 216u);
static_assert(sizeof(SInvocation) == 232u);
static_assert(offsetof(SExecutionProgress, native_source) == 64u);
static_assert(sizeof(SExecutionProgress) == 80u);
static_assert(std::is_standard_layout_v<SExecutionIntent> && std::is_trivially_copyable_v<SExecutionIntent>);

}   //  namespace modules
