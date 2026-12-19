
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    PlatformInput_test_cases.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    06 Nov 26
//
//  Synthetic input records through real routing, notifications and borrow cleanup.

#include "framework/system/system_ids.hpp"
#include "tests/support/provider_endpoint_fixture.hpp"
#include <cstring>
#include <cstdio>
#include <cwchar>
#include <thread>
#include <chrono>
#include "platform/runtime/platform_runtime.hpp"
#include "framework/platform/input_reader.hpp"
#include "host/assets/asset_repository.hpp"
#include "host/runtime/services/service_router.hpp"
#include "host/runtime/host_restrictions.hpp"
#include "tests/support/test_context.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include "framework/services/service_borrow_client.hpp"
#include "tests/support/input_schema.hpp"
#include "tests/input_host/platform_access.hpp"
#if MV_PLATFORM_WINDOWS
#include "platform/windows_include.hpp"
#include "platform/native/windows/input_windows.hpp"
#elif MV_PLATFORM_LINUX
#include "tests/support/evdev.hpp"
#include "tests/support/test_allocator.hpp"
#include "tests/support/test_scopes.hpp"
#include "platform/native/x11/input_x11.hpp"
#include <cmath>
#include <cstdlib>
#include <sys/socket.h>
#include <xcb/xcb.h>
#include <xcb/xinput.h>
#include <xkbcommon/xkbcommon.h>
#include <xkbcommon/xkbcommon-compose.h>
#endif

namespace platform::runtime
{
struct SPlatformInputTestAccess
{
    static std::uint32_t mapper_turn(const CPlatformRuntime& runtime) noexcept
    {
        return runtime.m_mapper_turn;
    }
    static void progress_mappers(CPlatformRuntime& runtime,
        const platform::threading::SAwakeClock clock, const std::uint64_t budget) noexcept
    {
        const platform::threading::SAwakeClock saved = runtime.m_clock;
        runtime.m_clock = clock;
        runtime.progress_mappers(budget);
        runtime.m_clock = saved;
    }
    static unsigned configuration_storage(const CPlatformRuntime& runtime) noexcept
    {
        unsigned count = 0u;
        for (const CPlatformRuntime::SConfiguration& configuration : runtime.m_configurations)
        {
            if (configuration.data) ++count;
        }
        return count;
    }
    static bool preparing(const CPlatformRuntime& runtime) noexcept
    {
        return runtime.m_preparation.configuration >= 0;
    }
    static bool configuration_used(const CPlatformRuntime& runtime, const input::SInstallationToken token) noexcept
    {
        return runtime.configuration_used(token);
    }
    static EInputPost post_action(CInputConnection& connection, const input::SActionInputV1& record) noexcept
    {
        return connection.post_action(record);
    }
    static EInputPost post_text(CInputConnection& connection, const input::STextInputV1& record) noexcept
    {
        return connection.post_text(record);
    }
    static bool install(CPlatformRuntime& runtime, const input::EConnection kind) noexcept
    {
        const std::int32_t slot = runtime.m_input_installations.emplace();
        if (slot < 0) return false;
        SInputInstallation& installation = *runtime.m_input_installations.get_object(slot);
        installation.token.value = static_cast<std::uint64_t>(kind);
        installation.kind = kind;
        installation.profile = 1u;
        if (!installation.contexts.resize(3u) || !installation.subjects.resize(3u))
        {
            return false;
        }
        for (std::uint32_t index = 0u; index < 3u; ++index)
        {
            installation.contexts[index] = index + 1u;
            installation.subjects[index] = index + 1u;
        }
        return true;
    }
    static void desktop_plan(CPlatformRuntime& runtime, const SInputPlan& plan) noexcept
    {
        SInputInstallation& installation = *runtime.m_input_installations.get_object(runtime.m_input_installations.first_live());
        installation.plan = &plan;
        installation.binding_count = plan.bindings.size();
    }
    static CInputConnection* connection(CPlatformRuntime& runtime, const input::EConnection kind) noexcept
    {
        TInstance<CInputConnection>& owned = runtime.m_inputs[(kind == input::EConnection::desktop) ? 0u : 1u];
        return owned ? &*owned : nullptr;
    }
    static void saturate_acquisitions(CPlatformRuntime& runtime, const bool busy) noexcept
    {
        for (std::uint32_t index = 0u; index < 32u; ++index)
        {
            runtime.m_completions[index].live = busy;
        }
    }
    static void exhaust_sequence(CInputConnection& connection) noexcept
    {
        connection.m_state.committed = UINT64_MAX;
    }
    static input::CInputPublication& publication(CInputConnection& connection) noexcept
    {
        return connection.m_publication;
    }
    static void late_dispatch(CPlatformRuntime& runtime) noexcept { runtime.m_native_first = true; }
#if MV_PLATFORM_LINUX
    static const native::SControllers& controllers(const CPlatformRuntime& runtime) noexcept
    {
        return runtime.m_controllers;
    }
    static const native::SControllerInfo* info(const CPlatformRuntime& runtime, const std::uint64_t instance) noexcept
    {
        for (const CPlatformRuntime::SDevice& device : runtime.m_devices)
        {
            if (device.token && (device.info.device == instance))
            {
                return &device.info;
            }
        }
        return nullptr;
    }
    static int descriptor(const CPlatformRuntime& runtime) noexcept { return runtime.m_window.native.wait_source.descriptor; }
    static xcb_window_t client(const CPlatformRuntime& runtime) noexcept { return runtime.m_window.native.x11.client; }
#endif
    static native::ECaptureOperation capture(const CPlatformRuntime& runtime) noexcept { return runtime.m_window.native.capture; }
    static std::uintptr_t handle(const CPlatformRuntime& runtime) noexcept { return runtime.m_window.native.handle; }
    static const native::SDesktop& desktop(const CPlatformRuntime& runtime) noexcept { return runtime.m_window.native.desktop; }
    static CInputConnection* connection(CPlatformRuntime& runtime, const input::SConnectionToken token) noexcept { return runtime.find_input(token); }
    static input::SCatalogueSnapshot catalogue(const CPlatformRuntime& runtime) noexcept { return runtime.m_catalogue; }
    static std::uint64_t device(const CPlatformRuntime& runtime, const std::uint64_t native) noexcept
    {
        for (const CPlatformRuntime::SDevice& device : runtime.m_devices)
        {
            if (device.token && (device.info.device == native)) return device.token;
        }
        return 0u;
    }
};
}

namespace platform::input
{
struct SInputPublicationTestAccess
{
    static void revision(CInputPublication& publication, const std::uint32_t revision) noexcept
    {
        publication.m_revision.store(revision);
    }
};

struct SInputReaderTestAccess
{
    static void copy_action(CInputReader& reader) noexcept
    {
        reader.m_has_action = reader.m_view->actions->read(reader.m_action);
    }
};
}

namespace
{

using tests::TTestContext;
using namespace services;
using namespace platform::input;
using platform::runtime::CInputConnection;
using platform::runtime::EInputPost;
using platform::runtime::SPlatformInputTestAccess;

//==============================================================================
//  Clock, native input and controller test doubles
//==============================================================================

struct SClock
{
    std::uint64_t time{ 100u };
    std::uint64_t charge{};
    bool native_time{};
    static platform::threading::WaitError read(void* const context, std::uint64_t& time) noexcept
    {
        SClock& clock = *static_cast<SClock*>(context);
        if (clock.native_time)
        {
            return platform::threading::query_awake_nanoseconds(time);
        }
        time = clock.time;
        clock.time += clock.charge;
        return {};
    }
    platform::threading::SAwakeClock source() noexcept { return { this, &read }; }
};

struct SNative
{
    unsigned retired{}, destroyed{}, samples{};
    std::uint64_t sample_epoch{};
    bool reply{};
    EServiceStatus preparation{ EServiceStatus::busy };
    std::uint64_t committed_at_failure{};
    bool fail_dispatch{ false };
    bool captured{}, revoke_during_capture{}, fail_release{}, deny_grab{};
    unsigned grabs{}, releases{};
    static inline SNative* current{ nullptr };
    static EServiceStatus create(platform::native::SWindow& window) noexcept
    {
        window.handle = 71u;
        window.instance = 72u;
        platform::windows::SWindowObservation value;
        value.pixel_width = 800u;
        value.pixel_height = 600u;
        value.extent_valid = 1u;
        value.mode = platform::windows::EWindowMode::windowed;
        value.visibility = platform::windows::EVisibility::shown;
        window.runtime->native_observation(value);
        window.established = true;
        return EServiceStatus::success;
    }
    static bool dispatch(platform::native::SWindow& window, const std::uint64_t) noexcept
    {
        if (current->fail_dispatch)
        {
            const CInputConnection* const connection = SPlatformInputTestAccess::connection(*window.runtime, EConnection::desktop);
            current->committed_at_failure = connection ? connection->snapshot().committed : 0u;
            window.runtime->native_failure(7u);
        }
        return true;
    }
    static bool destroy(platform::native::SWindow& window) noexcept
    {
        ++current->destroyed;
        current->captured = false;
        window.handle = window.instance = 0u;
        return true;
    }
    static const platform::native::SWindowAdapter& adapter() noexcept
    {
        static const platform::native::SWindowAdapter adapter{ &create, &dispatch, &destroy };
        return adapter;
    }
    static bool prepare_dispatch(platform::native::SWindow& window, const std::uint64_t budget) noexcept
    {
        using platform::native::EDesktopAttachment;
        window.work_pending = false;
        if ((window.attachment == EDesktopAttachment::preparing) && (current->preparation != EServiceStatus::busy))
        {
            window.desktop_status = current->preparation;
            window.attachment = EDesktopAttachment::complete;
        }
        if (window.attachment == EDesktopAttachment::retiring)
        {
            ++current->retired;
            window.attachment = EDesktopAttachment::idle;
        }
        return dispatch(window, budget);
    }
    static bool readable(const platform::native::SWindow&) noexcept
    {
        return current->reply;
    }
    static bool sample_dispatch(platform::native::SWindow& window, const std::uint64_t budget) noexcept
    {
        if (!prepare_dispatch(window, budget)) return false;
        if (current->reply)
        {
            current->reply = false;
            window.desktop_waiting = false;
            platform::runtime::SInputObservation baseline;
            window.runtime->desktop_quiet(baseline, current->sample_epoch);
        }
        if (!window.desktop_waiting && window.runtime->desktop_cutover_pending())
        {
            ++current->samples;
            window.desktop_waiting = true;
            current->sample_epoch = window.runtime->desktop_epoch();
        }
        return true;
    }
    static bool capture(platform::native::SWindow& window, const bool acquire) noexcept
    {
        if (!acquire && current->fail_release)
        {
            return false;
        }
        current->captured = acquire;
        if (acquire && current->revoke_during_capture) window.runtime->input_focus(false);
        return true;
    }
    static bool desktop_dispatch(platform::native::SWindow& window, const std::uint64_t budget) noexcept
    {
        platform::runtime::SInputObservation baseline;
        window.runtime->desktop_quiet(baseline, window.runtime->desktop_epoch());
        return dispatch(window, budget);
    }
    static bool capture_dispatch(platform::native::SWindow& window, const std::uint64_t budget) noexcept
    {
        using platform::native::ECaptureOperation;
        if (!prepare_dispatch(window, budget)) return false;
        platform::runtime::SInputObservation baseline;
        window.runtime->desktop_quiet(baseline, window.runtime->desktop_epoch());
        if (window.runtime->begin_capture())
        {
            if (window.capture == ECaptureOperation::acquiring) ++current->grabs;
            else ++current->releases;
        }
        if (current->reply)
        {
            current->reply = false;
            const bool grabbing = window.capture == ECaptureOperation::acquiring;
            const bool success = grabbing ? !current->deny_grab : !current->fail_release;
            if (success) current->captured = grabbing;
            window.runtime->capture_reply(success);
            if (!grabbing && !success) window.runtime->native_failure(7u);
        }
        return true;
    }
    static const platform::native::SWindowAdapter& capture_adapter() noexcept
    {
        static const platform::native::SWindowAdapter adapter{ &create, &capture_dispatch, &destroy, nullptr, nullptr, true, true };
        return adapter;
    }
    static const platform::native::SWindowAdapter& desktop_adapter() noexcept
    {
        static const platform::native::SWindowAdapter adapter{ &create, &desktop_dispatch, &destroy, &capture };
        return adapter;
    }
};

struct SControllers
{
    struct SDevice
    {
        bool connected{}, history_lost{}, baseline_wait{};
        platform::native::SControllerInfo info;
        platform::native::SControllerReading latest, queued[16]{};
        std::uint32_t head{}, count{}, reads{};
        std::uint64_t ordinal{};
    } devices[k_device_capacity];
    bool available{ true };
    bool eligible{ true }, delay_resume{};
    std::uint32_t eligibility_calls{};
    static inline SControllers* current{};
    static bool initialise(platform::native::SControllers& source) noexcept
    {
        if (!current->available) return false;
        source.state = current;
        source.runtime->controller_backend(EControllerBackend::ready);
        return true;
    }
    static void dispatch(platform::native::SControllers& source, const std::uint64_t) noexcept { source.work_pending = false; }
    static void eligibility(platform::native::SControllers& source, const bool eligible) noexcept
    {
        SControllers& self = *static_cast<SControllers*>(source.state);
        self.eligible = eligible;
        ++self.eligibility_calls;
        if (eligible && self.delay_resume)
        {
            for (SDevice& device : self.devices) device.baseline_wait = device.connected;
        }
    }
    static platform::native::EControllerRead read(platform::native::SControllers& source,
        const std::uint64_t instance, const bool baseline, platform::native::SControllerReading& reading) noexcept
    {
        SControllers& self = *static_cast<SControllers*>(source.state);
        for (SDevice& device : self.devices)
        {
            if (!device.connected || (device.info.device != instance))
            {
                continue;
            }
            ++device.reads;
            if (device.history_lost)
            {
                device.history_lost = false;
                return platform::native::EControllerRead::history_lost;
            }
            if (baseline)
            {
                if (device.baseline_wait)
                {
                    return platform::native::EControllerRead::empty;
                }
                reading = device.latest;
                device.head = device.count = 0u;
            }
            else if (device.count)
            {
                reading = device.queued[device.head];
                device.head = (device.head + 1u) & 15u;
                --device.count;
            }
            else return platform::native::EControllerRead::empty;
            reading.ordinal = ++device.ordinal;
            return platform::native::EControllerRead::reading;
        }
        return platform::native::EControllerRead::disconnected;
    }
    static bool destroy(platform::native::SControllers& source) noexcept { source.state = nullptr; return true; }
    static const platform::native::SControllerAdapter& adapter() noexcept
    {
        static const platform::native::SControllerAdapter result{ &initialise, &dispatch, &read, &destroy, &eligibility };
        return result;
    }
    void attach(platform::runtime::CPlatformRuntime& runtime, const std::uint32_t slot, const std::uint64_t instance) noexcept
    {
        SDevice& device = devices[slot];
        device = {};
        device.connected = true;
        device.info.device = instance;
        device.info.vendor = 0x045eu;
        device.info.product = 0x028eu;
        std::memcpy(device.info.name, "Synthetic pad", 14u);
        runtime.controller_arrived(device.info);
    }
    void sample(const std::uint32_t slot, const platform::native::SControllerReading& reading) noexcept
    {
        SDevice& device = devices[slot];
        device.latest = reading;
        if (device.count == 16u) device.history_lost = true;
        else device.queued[(device.head + device.count++) & 15u] = reading;
    }
};

//==============================================================================
//  Recorded events and input fixture
//==============================================================================

struct SReceived
{
    ServiceReply reply;
    bool second{ false };
};

struct SFixture
{
    TTestContext& tests;
    SClock clock;
    SNative native;
    SControllers controllers;
    platform::threading::COwnerWait wake;
    host::CHostRestrictions restrictions{ clock.source() };
    tests::SCommonEndpointFixture client{ module_ids::executive, 101u }, other{ module_ids::rendering, 102u };
    tests::SCommonEndpointFixture provider{ module_ids::platform, 103u };
    host::CServiceRouter router;
    modules::SHostExecutionContext execution;
    tests::CProviderEndpointFixture exchanges;
    static modules::ESubmission MV_STD_ABI_CALL facade_post(void* const cookie, const modules::SDestination& destination,
        const threading::CErasedPodMsg& message) noexcept
    {
        SFixture& self = *static_cast<SFixture*>(cookie);
        if (destination.kind != modules::SDestination::EKind::host)
        {
            return modules::ESubmission::invalid;
        }
        return tests::submit_common_pod(self.provider, message);
    }
    static inline const modules::SCommunicationV1 facade_functions{ &facade_post };
    modules::CCommunication communication{ facade_functions, this };
    modules::SExecutionContext context;
    TInstance<platform::runtime::CPlatformRuntime> runtime;
    SServiceRoute route, other_route, window_route, other_window_route;
    std::uint64_t sequence{ 1u };
    SReceived history[512]{};
    std::uint32_t history_count{ 0u };
    bool completion_busy{ false }, defer_offer{}, offer_held{}, early_quiet{};
    threading::CErasedPodMsg deferred_offer;
    modules::SExecutionProgress progress;
    std::uint64_t invocation_budget{ 2000000u };
    bool callback_failed{ false }, expect_failure{ false }, stop_sent{};
    void invoke(const modules::SInvocation& invocation, modules::SExecutionProgress& result) noexcept
    {
        const modules::EExecutionStatus status = runtime->handle(invocation, result);
        if (status != modules::EExecutionStatus::success)
        {
            callback_failed = true;
            TEST_EXPECT(tests, (expect_failure && (status == modules::EExecutionStatus::failed)));
        }
    }
    CAssetRepository assets;
    schema::CPreparedSchema conditioned;
    std::string source;
    threading::CErasedPodMsg host_requests[4];
    unsigned host_request_count{}, schema_requests{}, schema_releases{};
    bool hold_schema{ false }, hold_release{ false }, post_busy{ false };
    EAssetStatus schema_status{ EAssetStatus::success };

    static EServiceStatus MV_STD_ABI_CALL post(void* const context, const threading::CErasedPodMsg* const message) noexcept
    {
        SFixture& self = *static_cast<SFixture*>(context);
        if (self.post_busy || (self.host_request_count == 4u)) return EServiceStatus::busy;
        self.host_requests[self.host_request_count++] = *message;
        return EServiceStatus::success;
    }
    static EServiceStatus MV_STD_ABI_CALL commit(void* const context, const ServiceReply* const reply) noexcept
    {
        SFixture& self = *static_cast<SFixture*>(context);
        return self.completion_busy ? EServiceStatus::busy : self.router.commit_resource(self.provider, *reply);
    }
    CAssetId schema_source(const unsigned extra = 0u)
    {
        source = tests::input_schema(extra);
        TEST_EXPECT(tests, assets.initialise());
        return assets.insert(CErasedOwner::create<RawAssetTransfer>());
    }
    void host_step() noexcept
    {
        if (!host_request_count) return;
        const threading::CErasedPodMsg message = host_requests[0];
        SchemaPrepareRequest prepare;
        AssetReleaseRequest release;
        if (message.copy_payload_to(prepare))
        {
            if (hold_schema) return;
            SchemaPrepareResult reply;
            if (schema_status != EAssetStatus::success)
            {
                reply.status = schema_status;
                TEST_EXPECT(tests, provider.post(threading::make_pod_message(message.query_async_slot(), reply)));
                --host_request_count;
                return;
            }
            const bool prepared = conditioned.prepare({ reinterpret_cast<const std::uint8_t*>(source.data()), source.size() },
                prepare.policy, prepare.limits, reply.diagnostic);
            if (!prepared)
            {
                std::printf("Synthetic schema: status %u, stage %u, reason %u, line %u, column %u\n",
                    static_cast<unsigned>(reply.diagnostic.status), reply.diagnostic.stage, reply.diagnostic.reason,
                    reply.diagnostic.line, reply.diagnostic.column);
            }
            TEST_EXPECT(tests, prepared);
            reply.status = EAssetStatus::success;
            reply.acquisition = CAssetAcquisitionId{ ++schema_requests };
            reply.descriptor = conditioned.descriptor();
            TEST_EXPECT(tests, provider.post(threading::make_pod_message(message.query_async_slot(), reply)));
        }
        else if (message.copy_payload_to(release))
        {
            if (hold_release) return;
            ++schema_releases;
            conditioned.clear();
            TEST_EXPECT(tests, provider.post(threading::make_pod_message(message.query_async_slot(),
                AssetReleaseResult{ release.acquisition, EAssetStatus::success })));
        }
        else TEST_EXPECT(tests, false);
        --host_request_count;
        for (unsigned index = 0u; index < host_request_count; ++index) host_requests[index] = host_requests[index + 1u];
    }

    static EServiceStatus MV_STD_ABI_CALL complete(void* const context, const ServiceReply* const reply) noexcept
    {
        SFixture& self = *static_cast<SFixture*>(context);
        return self.completion_busy ? EServiceStatus::busy : self.router.complete(self.provider, *reply);
    }
    static EServiceStatus MV_STD_ABI_CALL prepare(void* const context, const SServiceBorrowOffer* const offer,
        SServiceBorrow* const borrow) noexcept
    {
        SFixture& self = *static_cast<SFixture*>(context);
        return self.router.prepare_borrow(self.provider, *offer, *borrow);
    }
    static EServiceStatus MV_STD_ABI_CALL begin(void* const context, const SServiceBorrow borrow) noexcept
    {
        SFixture& self = *static_cast<SFixture*>(context);
        return self.router.begin_borrow_retirement(self.provider, borrow);
    }
    static EServiceStatus MV_STD_ABI_CALL finish(void* const context, const SServiceBorrow borrow) noexcept
    {
        SFixture& self = *static_cast<SFixture*>(context);
        return self.router.finish_borrow_retirement(self.provider, borrow);
    }
    static EServiceStatus MV_STD_ABI_CALL bind(void* const context, const SServiceBorrow borrow,
        const SNotificationRegistration registration, threading::SNotificationEndpoint* const endpoint) noexcept
    {
        SFixture& self = *static_cast<SFixture*>(context);
        return self.router.bind_borrow_notification(self.provider, borrow, registration, *endpoint);
    }
    static modules::SRestrictionEnterResult MV_STD_ABI_CALL enter(void* const context, const modules::SRestrictionReason reason) noexcept
    {
        return static_cast<SFixture*>(context)->restrictions.enter(reason);
    }
    static modules::ERestrictionStatus MV_STD_ABI_CALL leave(void* const context, const modules::SRestrictionScope scope) noexcept
    {
        return static_cast<SFixture*>(context)->restrictions.leave(scope);
    }
    static modules::SHostMaintenanceResult MV_STD_ABI_CALL maintain(void* const) noexcept
    {
        modules::SHostMaintenanceResult result;
        result.status = modules::EMaintenanceStatus::success;
        return result;
    }
    explicit SFixture(TTestContext& tests, const bool seed = true,
        const platform::native::SWindowAdapter& adapter = SNative::adapter(),
        const platform::native::SControllerAdapter& controller_adapter = SControllers::adapter()) noexcept : tests{ tests }
    {
        SNative::current = &native;
        SControllers::current = &controllers;
        TEST_EXPECT(tests, (wake.initialise().code == platform::threading::EWaitError::none));
        client.phase = other.phase = provider.phase = host::EClientPhase::ready;
        client.owner_wake = other.owner_wake = provider.owner_wake = wake.endpoint();
        execution.restriction = restrictions.reader();
        context.instance = provider.instance;
        context.communication = &communication;
        execution.native_context = this;
        execution.enter_restriction = &enter;
        execution.leave_restriction = &leave;
        execution.maintain_host = &maintain;
        context.execution = &execution;
        context.owner_wake = wake.endpoint();
        TEST_EXPECT(tests, (runtime.emplace(context, adapter, clock.source(), controller_adapter) && runtime->initialise()));
        if (seed)
        {
            TEST_EXPECT(tests, SPlatformInputTestAccess::install(*runtime, EConnection::desktop));
            TEST_EXPECT(tests, SPlatformInputTestAccess::install(*runtime, EConnection::controller));
        }
        route = open(client, k_input_contract);
        other_route = open(other, k_input_contract);
        window_route = open(client, platform::windows::k_window_contract);
    }
    SServiceRoute open(tests::SCommonEndpointFixture& recipient, const SServiceContract contract) noexcept
    {
        const modules::SDeclaredService contracts[]{ { platform::windows::k_window_contract, modules::EServiceDispatch::coordinator },
            { k_input_contract, modules::EServiceDispatch::coordinator } };
        host::SServiceProvider advertisement{ &provider, contracts, 2u };
        host::CRetainedReplies::CDispatch dispatch{ *recipient.pending_replies, 1u };
        TEST_EXPECT(tests, dispatch);
        TEST_EXPECT(tests, recipient.reserve_replies(1u));
        router.open({ module_ids::platform, contract.number, contract.version, { sequence++ } }, 1, recipient, &advertisement);
        OpenServiceResult result;
        TEST_EXPECT(tests, (recipient.received(0).copy_payload_to(result) && (result.status == EServiceStatus::success)));
        recipient.discard(1u);
        return result.route;
    }
    void collect() noexcept
    {
        for (tests::SCommonEndpointFixture* const recipient : { &client, &other })
        {
            const std::uint32_t count = recipient->pending();
            for (std::uint32_t index = 0u; index < count; ++index)
            {
                ServiceReply reply;
                if (recipient->received(index).copy_payload_to(reply))
                {
                    TEST_EXPECT(tests, (history_count < 512u));
                    if (history_count < 512u) history[history_count++] = { reply, recipient == &other };
                }
            }
            recipient->discard(count);
        }
    }
    std::uint64_t submit(const std::uint16_t opcode, const void* const payload, const std::uint16_t size,
        const bool second = false, const bool window = false) noexcept
    {
        tests::SCommonEndpointFixture& recipient = second ? other : client;
        ServiceRequest request;
        request.route = window ? (second ? other_window_route : window_route) : (second ? other_route : route);
        request.request.value = sequence++;
        request.opcode = opcode;
        request.payload_size = size;
        if (size) std::memcpy(request.payload, payload, size);
        TEST_EXPECT(tests, recipient.reserve_replies(2u));
        host::CRetainedReplies::CDispatch dispatch{ *recipient.pending_replies, 2u };
        TEST_EXPECT(tests, dispatch);
        router.request(request, static_cast<std::int32_t>(request.request.value), recipient);
        return request.request.value;
    }
    template<typename T>
    std::uint64_t submit(const ECommand opcode, const T& payload, const bool second = false) noexcept
    {
        return submit(static_cast<std::uint16_t>(opcode), &payload, sizeof(payload), second);
    }
    void progress_routes() noexcept
    {
        router.progress();
        for (host::SClientRecord* const recipient : { &client, &other, &provider })
        {
            tests::progress_service_outputs(router, *recipient);
        }
        router.progress();
    }

    void step() noexcept
    {
        host_step();
        for (unsigned turn = 0u; turn < 16u; ++turn)
        {
            progress_routes();
            (void)exchanges.progress(*this);
            TEST_EXPECT(tests, restrictions.begin_invocation(provider.instance, true));
            modules::SExecutionProgress result;
            modules::SInvocation invocation;
            invocation.time_budget_ns = invocation_budget;
            threading::CErasedPodMsg incoming;
            for (std::uint32_t count = 0u; (count < 64u) && provider.channel->read_preamble_pod(incoming); ++count)
            {
                ProviderOperationResult offer;
                if (defer_offer && incoming.copy_payload_to(offer) && offer.borrow.value)
                {
                    deferred_offer = incoming;
                    offer_held = true;
                    defer_offer = false;
                    continue;
                }
                ServiceBorrowControl control;
                if (offer_held && incoming.copy_payload_to(control) && (control.control == EServiceBorrowControl::consumer_quiescent))
                {
                    early_quiet = true;
                }
                invocation.event = modules::EExecutionEvent::message;
                invocation.message = &incoming;
                invoke(invocation, result);
            }
            if (offer_held && early_quiet)
            {
                invocation.event = modules::EExecutionEvent::message;
                invocation.message = &deferred_offer;
                invoke(invocation, result);
                offer_held = false;
            }
            invocation.event = modules::EExecutionEvent::service_async;
            invocation.message = nullptr;
            invoke(invocation, result);
            progress = result;
            TEST_EXPECT(tests, restrictions.end_invocation());
            const bool work = exchanges.progress(*this);
            progress_routes();
            collect();
            if (!work && !provider.channel->to_module.readable_count())
            {
                break;
            }
        }
    }

    SPreparedServiceBorrow prepared(const std::uint64_t request) const noexcept
    {
        for (std::uint32_t index = 0u; index < history_count; ++index)
        {
            const ServiceReply& reply = history[index].reply;
            if ((reply.request.value == request) && (reply.notice == EServiceNotice::prepared))
            {
                SPreparedServiceBorrow result;
                std::memcpy(&result, reply.payload, sizeof(result));
                return result;
            }
        }
        return {};
    }
    EServiceStatus terminal(const std::uint64_t request) const noexcept
    {
        for (std::uint32_t index = 0u; index < history_count; ++index)
        {
            const ServiceReply& reply = history[index].reply;
            if ((reply.request.value == request) && (reply.notice == EServiceNotice::completed))
            {
                return reply.status;
            }
        }
        return EServiceStatus::unavailable;
    }
    ServiceNotificationRegistered registration(const SPreparedServiceBorrow& borrow, const bool second = false,
        const bool window = false) noexcept
    {
        tests::SCommonEndpointFixture& recipient = second ? other : client;
        TEST_EXPECT(tests, recipient.reserve_replies(1u));
        host::CRetainedReplies::CDispatch dispatch{ *recipient.pending_replies, 1u };
        TEST_EXPECT(tests, dispatch);
        router.register_notification(recipient, { (window ? (second ? other_window_route : window_route) : (second ? other_route : route)), borrow.borrow }, 400);
        ServiceNotificationRegistered result;
        TEST_EXPECT(tests, recipient.received(recipient.pending() - 1u).copy_payload_to(result));
        collect();
        return result;
    }
    std::uint64_t window(const bool second = false) noexcept
    {
        const platform::windows::SCreateWindowV1 create;
        const std::uint64_t request = submit(static_cast<std::uint16_t>(platform::windows::EWindowCommand::create_window),
            &create, sizeof(create), second, true);
        step();
        for (unsigned turn = 0u; !prepared(request).borrow.value && (turn < 10000u); ++turn) step();
        const SPreparedServiceBorrow borrow = prepared(request);
        TEST_EXPECT(tests, (borrow.view.descriptor != nullptr));
        if (!borrow.view.descriptor) return 0u;
        const platform::windows::SWindowViewV1& view = *static_cast<const platform::windows::SWindowViewV1*>(borrow.view.descriptor);
        const ServiceNotificationRegistered registered = registration(borrow, second, true);
        const platform::windows::SWindowReady ready{ view.window, borrow.borrow, registered.registration };
        (void)submit(static_cast<std::uint16_t>(platform::windows::EWindowCommand::window_ready), &ready, sizeof(ready), second, true);
        step();
        return view.window.value;
    }
    void release(const SPreparedServiceBorrow& borrow, const bool second = false, const bool window = false) noexcept
    {
        tests::SCommonEndpointFixture& recipient = second ? other : client;
        const SServiceRoute source = window ? (second ? other_window_route : window_route) : (second ? other_route : route);
        router.release_borrow(recipient, { source, borrow.borrow });
        router.quiesce_borrow(recipient, { source, borrow.borrow });
    }
    void stop_now() noexcept
    {
        if (stop_sent) return;
        stop_sent = true;
        TEST_EXPECT(tests, restrictions.begin_invocation(provider.instance, true));
        router.close_provider_admission(provider);
        modules::SInvocation stop;
        stop.event = modules::EExecutionEvent::stop;
        stop.time_budget_ns = 0u;
        modules::SExecutionProgress stopped;
        invoke(stop, stopped);
        TEST_EXPECT(tests, restrictions.end_invocation());
    }
    ~SFixture() noexcept
    {
        invocation_budget = 2000000u;
        completion_busy = false;
        hold_schema = hold_release = post_busy = false;
        for (std::uint32_t index = 0u; index < history_count; ++index)
        {
            const SReceived& received = history[index];
            if (received.reply.notice == EServiceNotice::prepared)
            {
                SPreparedServiceBorrow borrow;
                std::memcpy(&borrow, received.reply.payload, sizeof(borrow));
                release(borrow, received.second, ((received.reply.route.value == window_route.value) ||
                    (received.reply.route.value == other_window_route.value)));
            }
        }
        stop_now();
        for (unsigned iteration = 0u; iteration < 10000u; ++iteration)
        {
            step();
            if (runtime->stopped() && router.provider_borrows_retired(provider))
            {
                break;
            }
        }
        TEST_EXPECT(tests, runtime->stopped());
        TEST_EXPECT(tests, router.provider_borrows_retired(provider));
        TEST_EXPECT(tests, !router.failed());
        TEST_EXPECT(tests, (callback_failed == expect_failure));
    }
};

struct SUse
{
    CInputReader reader;
    SPreparedServiceBorrow borrow;
    ServiceNotificationRegistered registered;
    const SInputEndpointV4* view{ nullptr };
    std::uint64_t acquisition{ 0u };
    bool second{ false };
    unsigned boundaries{ 0u }, records{ 0u };
    std::uint32_t cancellations{ 0u };
    ~SUse() noexcept { reader.close(); }
    bool acquire(SFixture& fixture, const EConnection kind, const bool other = false,
        const SInstallationToken installation = {}, const std::uint32_t profile = 1u, const std::uint32_t context = 1u,
        const std::uint64_t device = k_default_device, const std::uint64_t discovered_window = 0u) noexcept
    {
        second = other;
        if (kind == EConnection::desktop)
        {
            acquisition = fixture.submit(ECommand::acquire_desktop, SAcquireDesktop{ { discovered_window ? discovered_window : fixture.window() },
                { installation.value ? installation.value : 1u }, profile, context }, second);
        }
        else acquisition = fixture.submit(ECommand::acquire_controller,
            SAcquireController{ { installation.value ? installation.value : 2u }, device, profile, context }, second);
        fixture.step();
        for (std::uint32_t step = 0u; !fixture.prepared(acquisition).borrow.value && (step < 10000u); ++step) fixture.step();
        borrow = fixture.prepared(acquisition);
        TEST_EXPECT(fixture.tests, (borrow.view.descriptor != nullptr));
        if (!borrow.view.descriptor) return false;
        view = static_cast<const SInputEndpointV4*>(borrow.view.descriptor);
        TEST_EXPECT(fixture.tests, reader.install(*view, (second ? fixture.other.instance : fixture.client.instance)));
        return true;
    }
    void ready(SFixture& fixture) noexcept
    {
        registered = fixture.registration(borrow, second);
        TEST_EXPECT(fixture.tests, (registered.status == EServiceStatus::success));
        const std::uint64_t request = fixture.submit(ECommand::input_ready,
            SInputReady{ view->connection, registered.registration, { acquisition } }, second);
        fixture.step();
        TEST_EXPECT(fixture.tests, (fixture.terminal(request) == EServiceStatus::success));
    }
    void drain(SFixture& fixture) noexcept
    {
        for (unsigned iteration = 0u; iteration < 1024u; ++iteration)
        {
            SInputEvent event;
            const EInputRead result = reader.next(event, 4u);
            if (result == EInputRead::empty) return;
            if (result == EInputRead::cancelled) cancellations |= reader.take_cancellation();
            else if (result == EInputRead::boundary) ++boundaries;
            else if (result == EInputRead::record)
            {
                TEST_EXPECT(fixture.tests, (reader.validate(event) == EInputValidation::current));
                ++records;
            }
            else if ((result != EInputRead::progress) && (result != EInputRead::retry))
            {
                TEST_EXPECT(fixture.tests, false);
                return;
            }
        }
        TEST_EXPECT(fixture.tests, false);
    }
    void acknowledge(SFixture& fixture) noexcept
    {
        SBoundaryReady ready;
        TEST_EXPECT(fixture.tests, reader.boundary_ready(ready));
        (void)fixture.submit(ECommand::boundary_ready, ready, second);
        TEST_EXPECT(fixture.tests, reader.submitted(ready));
        fixture.step();
    }
    void activate(SFixture& fixture) noexcept { ready(fixture); drain(fixture); acknowledge(fixture); }
};

static SActionInputV1 action(const std::uint32_t subject = 1u) noexcept
{
    SActionInputV1 record;
    record.subject = subject;
    record.time_ns = 100u;
    record.kind = EActionKind::digital;
    record.payload[0] = 1u;
    return record;
}

static EInputPost post_action(CInputConnection& connection, const SActionInputV1& record) noexcept
{
    return SPlatformInputTestAccess::post_action(connection, record);
}

static STextInputV1 text() noexcept
{
    STextInputV1 record;
    record.time_ns = 100u;
    record.byte_count = 1u;
    record.payload[0] = 'a';
    return record;
}

void readiness_and_ordering(TTestContext& ctx)
{
    SFixture fixture{ ctx };
    SUse use;
    if (!use.acquire(fixture, EConnection::desktop)) return;
    CInputConnection& connection = *SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::desktop);
    TEST_EXPECT(ctx, (fixture.terminal(use.acquisition) == EServiceStatus::unavailable));
    TEST_EXPECT(ctx, (post_action(connection, action()) == EInputPost::suppressed));
    use.ready(fixture);
    use.drain(fixture);
    TEST_EXPECT(ctx, ((use.boundaries == 2u) && !use.records && !connection.snapshot().text_enabled));
    fixture.completion_busy = true;
    use.acknowledge(fixture);
    TEST_EXPECT(ctx, ((connection.snapshot().phase == EPhase::active) && (fixture.terminal(use.acquisition) == EServiceStatus::unavailable)));
    TEST_EXPECT(ctx, (post_action(connection, action()) == EInputPost::published));
    SInputEvent event;
    TEST_EXPECT(ctx, (use.reader.next(event) == EInputRead::record));
    TEST_EXPECT(ctx, (use.reader.validate(event) == EInputValidation::current));
    fixture.completion_busy = false;
    fixture.step();
    TEST_EXPECT(ctx, (fixture.terminal(use.acquisition) == EServiceStatus::success));
    const STextTarget target{ use.view->connection, connection.snapshot().transition, 123u };
    (void)fixture.submit(ECommand::enable_text, target);
    fixture.step();
    use.drain(fixture);
    use.acknowledge(fixture);
    TEST_EXPECT(ctx, (post_action(connection, action()) == EInputPost::published));
    TEST_EXPECT(ctx, (SPlatformInputTestAccess::post_text(connection, text()) == EInputPost::published));
    TEST_EXPECT(ctx, (post_action(connection, action()) == EInputPost::published));
    std::uint64_t last = 0u;
    for (const std::uint32_t stream : { k_actions, k_text, k_actions })
    {
        TEST_EXPECT(ctx, (use.reader.next(event) == EInputRead::record));
        const std::uint64_t sequence = (stream == k_actions) ? event.action.sequence : event.text.sequence;
        TEST_EXPECT(ctx, ((event.stream == stream) && (sequence > last)));
        last = sequence;
    }
    //  Deferred application is invalidated by a new context, before its marker.
    (void)fixture.submit(ECommand::select_context, SSelectContext{ use.view->connection, 2u, 0u });
    fixture.step();
    TEST_EXPECT(ctx, (use.reader.validate(event) == EInputValidation::stale));
    TEST_EXPECT(ctx, (use.reader.take_cancellation() == k_desktop));
    use.drain(fixture);
    use.acknowledge(fixture);
    TEST_EXPECT(ctx, (post_action(connection, action()) == EInputPost::published));
    TEST_EXPECT(ctx, (SPlatformInputTestAccess::post_text(connection, text()) == EInputPost::suppressed));
    const std::uint64_t stale = fixture.submit(ECommand::enable_text, target);
    fixture.step();
    TEST_EXPECT(ctx, (fixture.terminal(stale) == EServiceStatus::stale));
}

void pressure_and_recovery(TTestContext& ctx)
{
    SFixture fixture{ ctx };
    SUse use;
    if (!use.acquire(fixture, EConnection::desktop)) return;
    use.activate(fixture);
    CInputConnection& connection = *SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::desktop);
    (void)fixture.submit(ECommand::enable_text, STextTarget{ use.view->connection, connection.snapshot().transition, 10u });
    fixture.step();
    use.drain(fixture);
    use.acknowledge(fixture);
    for (unsigned index = 0u; index < k_action_capacity; ++index)
    {
        TEST_EXPECT(ctx, (post_action(connection, action()) == EInputPost::published));
    }
    for (unsigned index = 0u; index < k_text_capacity; ++index)
    {
        TEST_EXPECT(ctx, (SPlatformInputTestAccess::post_text(connection, text()) == EInputPost::published));
    }
    TEST_EXPECT(ctx, (post_action(connection, action()) == EInputPost::overflow));
    const std::uint64_t generation = connection.snapshot().action_generation;
    const std::uint64_t committed = connection.snapshot().committed;
    TEST_EXPECT(ctx, (post_action(connection, action()) == EInputPost::suppressed));
    fixture.step();
    TEST_EXPECT(ctx, ((connection.snapshot().action_generation == generation) && (connection.snapshot().committed == committed) && !fixture.progress.work_pending));
    TEST_EXPECT(ctx, (SPlatformInputTestAccess::post_text(connection, text()) == EInputPost::overflow));
    TEST_EXPECT(ctx, (connection.snapshot().pending == k_desktop));
    TEST_EXPECT(ctx, ((connection.snapshot().action_loss == 2u) && (connection.snapshot().text_loss == 1u)));
    TEST_EXPECT(ctx, (fixture.wake.begin_cycle().code == platform::threading::EWaitError::none));
    use.drain(fixture);
    platform::threading::CWaitDeadline deadline;
    TEST_EXPECT(ctx, (deadline.set_after_nanoseconds(0u).code == platform::threading::EWaitError::none));
    TEST_EXPECT(ctx, (fixture.wake.wait(deadline).status == platform::threading::EOwnerWaitStatus::activity));
    TEST_EXPECT(ctx, (!use.records && (use.cancellations == k_desktop)));
    fixture.step();
    use.drain(fixture);
    SBoundaryReady old;
    TEST_EXPECT(ctx, use.reader.boundary_ready(old));
    //  A new context supersedes both just-observed markers; old ack has no effect.
    (void)fixture.submit(ECommand::select_context, SSelectContext{ use.view->connection, 2u, 0u });
    const std::uint64_t stale = fixture.submit(ECommand::boundary_ready, old);
    fixture.step();
    TEST_EXPECT(ctx, ((fixture.terminal(stale) == EServiceStatus::stale) && (connection.snapshot().pending == k_desktop)));
    use.drain(fixture);
    use.acknowledge(fixture);
    TEST_EXPECT(ctx, (post_action(connection, action()) == EInputPost::published));
    use.drain(fixture);
    TEST_EXPECT(ctx, (use.records == 1u));
}

void independent_streams_and_validation(TTestContext& ctx)
{
    SFixture fixture{ ctx };
    SUse desktop, controller;
    if (!desktop.acquire(fixture, EConnection::desktop) || !controller.acquire(fixture, EConnection::controller, true))
    {
        return;
    }
    desktop.activate(fixture);
    controller.activate(fixture);
    CInputConnection& connection = *SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::desktop);
    CInputConnection& independent = *SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::controller);
    (void)fixture.submit(ECommand::enable_text, STextTarget{ desktop.view->connection, connection.snapshot().transition, 5u });
    fixture.step();
    desktop.drain(fixture);
    desktop.acknowledge(fixture);
    const std::uint64_t action_generation = connection.snapshot().action_generation;
    for (unsigned index = 0u; index < k_text_capacity; ++index) TEST_EXPECT(ctx, (SPlatformInputTestAccess::post_text(connection, text()) == EInputPost::published));
    TEST_EXPECT(ctx, (SPlatformInputTestAccess::post_text(connection, text()) == EInputPost::overflow));
    TEST_EXPECT(ctx, ((connection.snapshot().pending == k_text) && (connection.snapshot().action_generation == action_generation)));
    TEST_EXPECT(ctx, (post_action(connection, action()) == EInputPost::published));
    TEST_EXPECT(ctx, (post_action(independent, action()) == EInputPost::published));
    desktop.drain(fixture);
    controller.drain(fixture);
    TEST_EXPECT(ctx, ((desktop.records == 1u) && (controller.records == 1u)));
    fixture.step();
    desktop.drain(fixture);
    desktop.acknowledge(fixture);
    const std::uint64_t text_generation = connection.snapshot().text_generation;
    TEST_EXPECT(ctx, desktop.reader.cancel_application(k_text));
    (void)fixture.submit(ECommand::enable_text, STextTarget{ desktop.view->connection, connection.snapshot().transition, 5u });
    fixture.step();
    TEST_EXPECT(ctx, (connection.snapshot().text_generation == (text_generation + 1u)));
    desktop.drain(fixture);
    SBoundaryReady target_ready;
    TEST_EXPECT(ctx, desktop.reader.boundary_ready(target_ready));
    desktop.acknowledge(fixture);
    TEST_EXPECT(ctx, desktop.reader.resume_application(target_ready, k_text));
    STextInputV1 invalid = text();
    invalid.byte_count = 3u;
    invalid.payload[0] = 0xedu; invalid.payload[1] = 0xa0u; invalid.payload[2] = 0x80u;
    TEST_EXPECT(ctx, (SPlatformInputTestAccess::post_text(connection, invalid) == EInputPost::invalid));
    invalid.payload[0] = 0xe0u; invalid.payload[1] = 0x80u;
    TEST_EXPECT(ctx, (SPlatformInputTestAccess::post_text(connection, invalid) == EInputPost::invalid));
    TEST_EXPECT(ctx, (post_action(connection, action(999u)) == EInputPost::invalid));
    const std::uint64_t foreign = fixture.submit(ECommand::select_context, SSelectContext{ desktop.view->connection, 2u, 0u }, true);
    fixture.step();
    TEST_EXPECT(ctx, (fixture.terminal(foreign) == EServiceStatus::invalid_request));
    SPlatformInputTestAccess::exhaust_sequence(independent);
    TEST_EXPECT(ctx, (post_action(independent, action()) == EInputPost::failed));
    SInputEvent event;
    TEST_EXPECT(ctx, (controller.reader.next(event) == EInputRead::failed));
}

void deadlines_admission_and_retirement(TTestContext& ctx)
{
    {
        SFixture fixture{ ctx };
        const std::uint64_t invalid = fixture.submit(ECommand::acquire_controller, SAcquireController{ { 0u }, 0u, 1u, 1u });
        fixture.step();
        TEST_EXPECT(ctx, (fixture.terminal(invalid) == EServiceStatus::invalid_request));
        SPlatformInputTestAccess::saturate_acquisitions(*fixture.runtime, true);
        const std::uint64_t busy = fixture.submit(ECommand::acquire_controller, SAcquireController{ { 2u }, 0u, 1u, 1u });
        fixture.step();
        TEST_EXPECT(ctx, (fixture.terminal(busy) == EServiceStatus::busy));
        SPlatformInputTestAccess::saturate_acquisitions(*fixture.runtime, false);
        fixture.controllers.attach(*fixture.runtime, 0u, 17u);
        const std::uint64_t device = SPlatformInputTestAccess::device(*fixture.runtime, 17u);
        SUse use;
        if (!use.acquire(fixture, EConnection::controller))
        {
            return;
        }
        const std::uint64_t duplicate = fixture.submit(ECommand::acquire_controller, SAcquireController{ { 2u }, device, 1u, 1u });
        fixture.step();
        TEST_EXPECT(ctx, (fixture.terminal(duplicate) == EServiceStatus::occupied));
        fixture.clock.time += 4000000000u;
        use.ready(fixture);
        use.drain(fixture);
        //  Initial ack shares the original budget; InputReady does not restart it.
        fixture.clock.time += 1000000001u;
        fixture.step();
        TEST_EXPECT(ctx, (fixture.terminal(use.acquisition) == EServiceStatus::timed_out));
        TEST_EXPECT(ctx, (SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::controller) != nullptr));
        use.reader.close();
        fixture.release(use.borrow);
        fixture.step(); fixture.step();
        TEST_EXPECT(ctx, (SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::controller) == nullptr));
    }
    {
        SFixture fixture{ ctx };
        SUse use;
        if (!use.acquire(fixture, EConnection::controller))
        {
            return;
        }
        use.activate(fixture);
        use.reader.close();
        fixture.client.phase = host::EClientPhase::stopped;
        fixture.client.terminal_before_drain = fixture.client.incoming_drained = true;
        fixture.router.retire_client(fixture.client);
        fixture.step(); fixture.step(); fixture.step();
        TEST_EXPECT(ctx, (SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::controller) == nullptr));
    }
    {
        SFixture fixture{ ctx };
        SUse desktop, controller;
        if (!desktop.acquire(fixture, EConnection::desktop) || !controller.acquire(fixture, EConnection::controller, true))
        {
            return;
        }
        desktop.activate(fixture);
        controller.activate(fixture);
        //  Relinquish every window view; desktop's own dependency still protects it.
        for (std::uint32_t index = 0u; index < fixture.history_count; ++index)
        {
            const ServiceReply& reply = fixture.history[index].reply;
            if ((reply.route.value == fixture.window_route.value) && (reply.notice == EServiceNotice::prepared))
            {
                SPreparedServiceBorrow borrow;
                std::memcpy(&borrow, reply.payload, sizeof(borrow));
                fixture.release(borrow, false, true);
            }
        }
        fixture.step(); fixture.step();
        TEST_EXPECT(ctx, !fixture.native.destroyed);
        TEST_EXPECT(ctx, (SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::desktop)->snapshot().phase == EPhase::closing));
        TEST_EXPECT(ctx, (SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::controller)->snapshot().phase == EPhase::active));
        desktop.reader.close();
        fixture.release(desktop.borrow);
        fixture.runtime->enter_native_callback();
        fixture.step();
        TEST_EXPECT(ctx, !fixture.native.destroyed);
        fixture.runtime->leave_native_callback();
        fixture.step(); fixture.step();
        TEST_EXPECT(ctx, (fixture.native.destroyed == 1u));
    }
}

void copied_marker_and_bounded_snapshot(TTestContext& ctx)
{
    SFixture fixture{ ctx };
    SUse use;
    if (!use.acquire(fixture, EConnection::controller))
    {
        return;
    }
    use.ready(fixture);
    //  Deterministically model a marker copied before observing its generation.
    SInputReaderTestAccess::copy_action(use.reader);
    use.drain(fixture);
    TEST_EXPECT(ctx, (use.boundaries == 1u));
    use.acknowledge(fixture);
    CInputPublication publication;
    SInputSnapshot state;
    state.action_generation = UINT64_MAX - 7u;
    state.text_loss = 0x123456789abcdef0u;
    state.capture_grant = 0x1234567812345678u;
    state.capture_revision = 0x8765432187654321u;
    state.capture_revocations = 0xabcdef1234567890u;
    state.capture_reason = ECaptureReason::lost;
    state.ingress_loss = 0x1020304050607080u;
    state.ingress_pending = k_text;
    TEST_EXPECT(ctx, publication.publish(state));
    SInputSnapshot observed;
    TEST_EXPECT(ctx, ((publication.read(observed) == EStateRead::success) &&
        (observed.action_generation == state.action_generation) && (observed.text_loss == state.text_loss) &&
        (observed.capture_grant == state.capture_grant) && (observed.capture_revision == state.capture_revision) &&
        (observed.capture_revocations == state.capture_revocations) && (observed.capture_reason == ECaptureReason::lost) &&
        (observed.ingress_loss == state.ingress_loss) && (observed.ingress_pending == k_text)));
    SInputPublicationTestAccess::revision(publication, 3u);
    TEST_EXPECT(ctx, (publication.read(observed) == EStateRead::retry));
    SInputPublicationTestAccess::revision(publication, 0xfffffffcu);
    TEST_EXPECT(ctx, !publication.publish(state));
    TEST_EXPECT(ctx, ((publication.read(observed) == EStateRead::failed) && (observed.phase == EPhase::closing)));
    TEST_EXPECT(ctx, !publication.publish(state));
}

void transition_serialisation(TTestContext& ctx)
{
    SFixture fixture{ ctx };
    SUse use;
    if (!use.acquire(fixture, EConnection::desktop)) return;
    use.activate(fixture);
    CInputConnection& connection = *SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::desktop);
    TEST_EXPECT(ctx, (post_action(connection, action()) == EInputPost::published));
    const std::uint64_t generation = connection.snapshot().action_generation;
    TEST_EXPECT(ctx, use.reader.cancel_application(k_desktop));
    SInputEvent cancelled_event;
    TEST_EXPECT(ctx, (use.reader.next(cancelled_event) == EInputRead::cancelled));
    TEST_EXPECT(ctx, (use.reader.take_cancellation() == k_desktop));
    const std::uint64_t rejected = fixture.submit(ECommand::select_context, SSelectContext{ use.view->connection, 999u, 0u });
    fixture.step();
    TEST_EXPECT(ctx, (fixture.terminal(rejected) == EServiceStatus::invalid_request));
    TEST_EXPECT(ctx, (use.reader.next(cancelled_event) == EInputRead::empty));
    const std::uint64_t transition = fixture.submit(ECommand::select_context, SSelectContext{ use.view->connection, 1u, 0u });
    fixture.step();
    TEST_EXPECT(ctx, ((connection.snapshot().transition == transition) && (connection.snapshot().action_generation == (generation + 1u))));
    const std::uint64_t busy = fixture.submit(ECommand::select_context, SSelectContext{ use.view->connection, 2u, 0u });
    const std::uint64_t text_busy = fixture.submit(ECommand::enable_text, STextTarget{ use.view->connection, transition, 5u });
    fixture.step();
    TEST_EXPECT(ctx, ((fixture.terminal(busy) == EServiceStatus::busy) && (fixture.terminal(text_busy) == EServiceStatus::busy)));
    use.drain(fixture);
    SBoundaryReady ready, repeat;
    TEST_EXPECT(ctx, use.reader.boundary_ready(ready));
    TEST_EXPECT(ctx, use.reader.submitted(ready));
    TEST_EXPECT(ctx, !use.reader.boundary_ready(repeat));
    use.reader.retry_boundary(ready);
    TEST_EXPECT(ctx, use.reader.boundary_ready(repeat));
    use.acknowledge(fixture);
    TEST_EXPECT(ctx, use.reader.resume_application(ready, k_desktop));
    TEST_EXPECT(ctx, (post_action(connection, action()) == EInputPost::published));
    TEST_EXPECT(ctx, (post_action(connection, action(2u)) == EInputPost::published));
    //  Terminal revision publication still notifies the registered consumer.
    use.registered.reader.clear_pending();
    SInputPublicationTestAccess::revision(SPlatformInputTestAccess::publication(connection), 0xfffffffcu);
    TEST_EXPECT(ctx, (post_action(connection, action()) == EInputPost::failed));
    TEST_EXPECT(ctx, use.registered.reader.pending());
}

void eligible_pause_cancel_and_replacement(TTestContext& ctx)
{
    {
        SFixture fixture{ ctx };
        SUse use;
        if (!use.acquire(fixture, EConnection::controller))
        {
            return;
        }
        TEST_EXPECT(ctx, fixture.restrictions.begin_invocation(fixture.provider.instance, true));
        const modules::SRestrictionEnterResult scope = fixture.restrictions.enter({ 3u });
        TEST_EXPECT(ctx, (scope.status == modules::ERestrictionStatus::success));
        fixture.clock.time += 10000000000u;
        TEST_EXPECT(ctx, (fixture.restrictions.leave(scope.scope) == modules::ERestrictionStatus::success));
        TEST_EXPECT(ctx, fixture.restrictions.end_invocation());
        fixture.step();
        TEST_EXPECT(ctx, (fixture.terminal(use.acquisition) == EServiceStatus::unavailable));
        use.activate(fixture);
        const SConnectionToken old = use.view->connection;
        use.reader.close();
        fixture.release(use.borrow);
        fixture.step(); fixture.step();
        SUse replacement;
        if (!replacement.acquire(fixture, EConnection::controller, true))
        {
            return;
        }
        TEST_EXPECT(ctx, (replacement.view->connection.value != old.value));
        const std::uint64_t stale = fixture.submit(ECommand::boundary_ready, SBoundaryReady{ old, 1u, 0u }, true);
        fixture.step();
        TEST_EXPECT(ctx, (fixture.terminal(stale) == EServiceStatus::stale));
        replacement.activate(fixture);
    }
    {
        SFixture fixture{ ctx };
        CServiceBorrowClient consumer;
        const SServiceRequestId request{ fixture.sequence };
        TEST_EXPECT(ctx, consumer.begin(fixture.route, request, static_cast<std::uint16_t>(ECommand::acquire_controller)));
        (void)fixture.submit(ECommand::acquire_controller, SAcquireController{ { 2u }, 0u, 1u, 1u });
        //  Consume the acknowledgement, then cancel before exposing prepared data.
        ServiceReply acknowledged;
        TEST_EXPECT(ctx, fixture.client.received(0).copy_payload_to(acknowledged));
        TEST_EXPECT(ctx, consumer.observe(acknowledged));
        CancelServiceRequest cancel;
        TEST_EXPECT(ctx, consumer.cancel(fixture.route, request, cancel));
        fixture.step();
        for (std::uint32_t index = 0u; index < fixture.history_count; ++index)
        {
            const ServiceReply& reply = fixture.history[index].reply;
            if ((reply.request.value == request.value) && (reply.notice == EServiceNotice::prepared))
            {
                TEST_EXPECT(ctx, consumer.observe(reply));
            }
        }
        const SServiceBorrow borrow = consumer.borrow(fixture.route, request);
        TEST_EXPECT(ctx, (borrow.value && !consumer.view(borrow).descriptor));
        fixture.router.cancel_request(fixture.client, cancel);
        ReleaseServiceBorrow release;
        ServiceBorrowQuiescent quiet;
        TEST_EXPECT(ctx, consumer.release(borrow, release));
        TEST_EXPECT(ctx, consumer.quiesce(borrow, quiet));
        fixture.router.release_borrow(fixture.client, release);
        fixture.router.quiesce_borrow(fixture.client, quiet);
        fixture.step(); fixture.step();
        TEST_EXPECT(ctx, (SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::controller) == nullptr));
    }
}

void notification_failure_and_closure(TTestContext& ctx)
{
    threading::CWaitPredicate predicate;
    threading::CNotification notification;
    TEST_EXPECT(ctx, predicate.acquire_control());
    TEST_EXPECT(ctx, notification.initialise(predicate));
    SFixture fixture{ ctx };
    SUse use;
    if (!use.acquire(fixture, EConnection::controller)) return;
    use.activate(fixture);
    CInputConnection& connection = *SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::controller);
    connection.notification = notification.endpoint();
    predicate.release_control();
    TEST_EXPECT(ctx, (post_action(connection, action()) == EInputPost::failed));
    TEST_EXPECT(ctx, (connection.view.actions->readable_count() == 1u));
    TEST_EXPECT(ctx, (post_action(connection, action()) == EInputPost::closed));
    TEST_EXPECT(ctx, (connection.view.actions->readable_count() == 1u));
    SInputEvent event;
    TEST_EXPECT(ctx, (use.reader.next(event) == EInputRead::failed));
    use.reader.close();
    fixture.release(use.borrow);
    fixture.step(); fixture.step();
    TEST_EXPECT(ctx, (SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::controller) == nullptr));
}

void concurrent_merge_and_recovery(TTestContext& ctx, const bool defer_consumer)
{
    SFixture fixture{ ctx };
    SUse use;
    if (!use.acquire(fixture, EConnection::desktop)) return;
    use.activate(fixture);
    CInputConnection& connection = *SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::desktop);
    (void)fixture.submit(ECommand::enable_text, STextTarget{ use.view->connection, connection.snapshot().transition, 10u });
    fixture.step();
    use.drain(fixture);
    use.acknowledge(fixture);
    std::atomic<bool> done{ false }, finished{ false }, failed{ false }, ack_pending{ false };
    std::atomic<bool> consumer_released{ !defer_consumer };
    SBoundaryReady acknowledgement;
    constexpr std::uint32_t k_stress_records = 20000u;
    std::uint32_t applied = 0u;
    std::uint64_t last_applied = 0u;
    const std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    std::thread consumer{ [&]() noexcept
    {
        //  The delayed case forces both streams to overflow before any read.
        //  Recovery may then discard the entire burst, regardless of scheduler.
        while (!consumer_released.load(std::memory_order_acquire) && (std::chrono::steady_clock::now() < end))
        {
            std::this_thread::yield();
        }
        while (std::chrono::steady_clock::now() < end)
        {
            const bool producer_done = done.load(std::memory_order_acquire);
            SInputEvent event;
            const EInputRead result = use.reader.next(event, 4u);
            if (result == EInputRead::cancelled) (void)use.reader.take_cancellation();
            else if (result == EInputRead::record)
            {
                const std::uint64_t sequence = (event.stream == k_actions) ? event.action.sequence : event.text.sequence;
                if (sequence <= last_applied) failed.store(true);
                last_applied = sequence;
                ++applied;
            }
            else if ((result == EInputRead::failed) || (result == EInputRead::closing))
            {
                failed.store(true);
                break;
            }
            if (!ack_pending.load(std::memory_order_acquire))
            {
                SBoundaryReady ready;
                if (use.reader.boundary_ready(ready))
                {
                    acknowledgement = ready;
                    if (!use.reader.submitted(ready)) failed.store(true);
                    ack_pending.store(true, std::memory_order_release);
                }
            }
            if (producer_done && (result == EInputRead::empty) && !use.reader.snapshot().pending && !ack_pending.load())
            {
                finished.store(true);
                return;
            }
            std::this_thread::yield();
        }
        failed.store(true);
        finished.store(true);
    } };
    std::uint32_t produced = 0u;
    bool sentinel_committed = false;
    std::uint64_t sentinel_sequence = 0u;
    while (!finished.load() && (std::chrono::steady_clock::now() < end))
    {
        if (ack_pending.load(std::memory_order_acquire))
        {
            const EServiceStatus status = connection.acknowledge(acknowledgement);
            if ((status != EServiceStatus::success) && (status != EServiceStatus::stale)) failed.store(true);
            ack_pending.store(false, std::memory_order_release);
        }
        if (produced < k_stress_records)
        {
            const EInputPost result = (produced & 1u) ? SPlatformInputTestAccess::post_text(connection, text()) : post_action(connection, action());
            if ((result == EInputPost::invalid) || (result == EInputPost::closed) || (result == EInputPost::failed)) failed.store(true);
            ++produced;
            if (produced == k_stress_records) consumer_released.store(true, std::memory_order_release);
        }
        else if (!sentinel_committed && !connection.snapshot().pending)
        {
            //  Yield does not guarantee consumer progress: recovery may legally
            //  discard all earlier records. Require one fresh, readable record
            //  after the last overflow before asking the consumer to finish.
            const EInputPost result = post_action(connection, action());
            sentinel_committed = result == EInputPost::published;
            if (sentinel_committed)
            {
                sentinel_sequence = connection.snapshot().committed;
                done.store(true);
            }
            else if ((result == EInputPost::invalid) || (result == EInputPost::closed) || (result == EInputPost::failed))
            {
                failed.store(true);
                done.store(true);
                break;
            }
        }
        connection.progress(100u);
        std::this_thread::yield();
    }
    consumer.join();
    if (failed.load() || !finished.load() || !sentinel_committed || !applied || (last_applied != sentinel_sequence))
    {
        std::printf("Concurrent input: deferred=%u produced=%u applied=%u sentinel=%u failed=%u finished=%u pending=%u ack=%u last=%llu expected=%llu\n",
            static_cast<unsigned>(defer_consumer), produced, applied, static_cast<unsigned>(sentinel_committed),
            static_cast<unsigned>(failed.load()), static_cast<unsigned>(finished.load()), connection.snapshot().pending,
            static_cast<unsigned>(ack_pending.load()), static_cast<unsigned long long>(last_applied),
            static_cast<unsigned long long>(sentinel_sequence));
    }
    TEST_EXPECT(ctx, (!failed.load() && finished.load() && sentinel_committed &&
        (produced == k_stress_records) && (applied > 0u) && (last_applied == sentinel_sequence)));
    if (defer_consumer)
    {
        //  Without the sentinel this valid execution has applied == 0, which
        //  violated the original test's scheduler-dependent assertion.
        TEST_EXPECT(ctx, ((applied == 1u) && connection.snapshot().action_loss && connection.snapshot().text_loss));
    }
}

void local_cancellation_survives_overflow(TTestContext& ctx)
{
    SFixture fixture{ ctx };
    SUse use;
    if (!use.acquire(fixture, EConnection::controller)) return;
    use.activate(fixture);
    CInputConnection& connection = *SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::controller);
    TEST_EXPECT(ctx, use.reader.cancel_application(k_actions));
    for (unsigned index = 0u; index < k_action_capacity; ++index)
    {
        TEST_EXPECT(ctx, (post_action(connection, action()) == EInputPost::published));
    }
    TEST_EXPECT(ctx, (post_action(connection, action()) == EInputPost::overflow));
    use.drain(fixture);
    fixture.step();
    use.drain(fixture);
    use.acknowledge(fixture);
    TEST_EXPECT(ctx, (post_action(connection, action()) == EInputPost::published));
    use.drain(fixture);
    TEST_EXPECT(ctx, !use.records);
    (void)fixture.submit(ECommand::select_context, SSelectContext{ use.view->connection, 1u, 0u });
    fixture.step();
    use.drain(fixture);
    SBoundaryReady ready;
    TEST_EXPECT(ctx, use.reader.boundary_ready(ready));
    use.acknowledge(fixture);
    TEST_EXPECT(ctx, use.reader.resume_application(ready, k_actions));
    //  Transport publication does not carry physical rearming policy.
    SActionInputV1 release = action();
    release.payload[0] = 0u;
    TEST_EXPECT(ctx, (post_action(connection, release) == EInputPost::published));
    (void)fixture.submit(ECommand::select_context, SSelectContext{ use.view->connection, 2u, 0u });
    fixture.step();
    use.drain(fixture);
    use.acknowledge(fixture);
    TEST_EXPECT(ctx, (post_action(connection, action()) == EInputPost::published));
    use.drain(fixture);
    TEST_EXPECT(ctx, (use.records == 1u));
}

SInstallationToken installation_token(const SFixture& fixture, const std::uint64_t request)
{
    for (std::uint32_t index = 0u; index < fixture.history_count; ++index)
    {
        const ServiceReply& reply = fixture.history[index].reply;
        if ((reply.request.value == request) && (reply.notice == EServiceNotice::completed) &&
            (reply.status == EServiceStatus::success) && (reply.payload_size == sizeof(SInstallationResult)))
        {
            SInstallationResult result;
            std::memcpy(&result, reply.payload, sizeof(result));
            return result.installation;
        }
    }
    return {};
}

void mapper_clock_batch(TTestContext& ctx)
{
    using namespace platform::threading;
    struct SBudgetClock
    {
        unsigned calls{};
        unsigned expire_at{ 2u };
        bool failed{}, backwards{};
        static WaitError read(void* const context, std::uint64_t& value) noexcept
        {
            SBudgetClock& clock = *static_cast<SBudgetClock*>(context);
            const unsigned call = clock.calls++;
            if (call && clock.failed)
            {
                return { EWaitError::native_failure, 1u };
            }
            value = (call && clock.backwards) ? 99u :
                ((call >= clock.expire_at) ? 101u : 100u);
            return {};
        }
    };
    for (unsigned mode = 0u; mode < 4u; ++mode)
    {
        SFixture fixture{ ctx };
        SUse use;
        if (!use.acquire(fixture, EConnection::controller)) return;
        use.activate(fixture);
        platform::runtime::CInputMapper& mapper =
            SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::controller)->mapper();
        mapper.device(51u);
        platform::runtime::SInputObservation observation;
        observation.device = 51u;
        observation.ordinal = 1u;
        observation.kind = platform::runtime::EObservationKind::snapshot;
        observation.baseline = true;
        TEST_EXPECT(ctx, (mapper.submit(observation) == platform::runtime::EInputAdmission::accepted));
        SBudgetClock clock;
        clock.expire_at = (mode == 0u) ? 1u : 2u;
        clock.failed = mode == 2u;
        clock.backwards = mode == 3u;
        const SAwakeClock source{ &clock, &SBudgetClock::read };
        const std::uint32_t before = SPlatformInputTestAccess::mapper_turn(*fixture.runtime);
        SPlatformInputTestAccess::progress_mappers(*fixture.runtime, source, 0u);
        TEST_EXPECT(ctx, !clock.calls);
        const bool expected_failure = mode >= 2u;
        SPlatformInputTestAccess::progress_mappers(*fixture.runtime, source, 1u);
        const std::uint32_t after = SPlatformInputTestAccess::mapper_turn(*fixture.runtime);
        if (mode == 1u)
        {
            // Sixteen one-slot visits, not sixteen steps on the same connection.
            TEST_EXPECT(ctx, (clock.calls == 3u));
            TEST_EXPECT(ctx, (after == ((before + 16u) % 5u)));
            TEST_EXPECT(ctx, mapper.pending());
            SPlatformInputTestAccess::progress_mappers(*fixture.runtime, fixture.clock.source(), 500000u);
            TEST_EXPECT(ctx, !mapper.pending());
        }
        else
        {
            TEST_EXPECT(ctx, (after == before));
            TEST_EXPECT(ctx, (clock.calls == 2u));
            if (!expected_failure) TEST_EXPECT(ctx, mapper.pending());
        }
        // This seam invokes the mapper outside handle(); observe its failure
        // directly. Later callbacks must still make normal cleanup progress.
        TEST_EXPECT(ctx, (fixture.runtime->failed() == expected_failure));
        fixture.step();
    }

    // Four empty controller baselines each need 18 copy steps followed by
    // apply, raw, binding and finish. With the idle desktop still in rotation,
    // six 16-visit slices give each controller 19 or 20 steps, seven at least 22.
    SFixture fixture{ ctx };
    SUse controllers[k_controller_capacity];
    for (SUse& use : controllers)
    {
        if (!use.acquire(fixture, EConnection::controller))
        {
            return;
        }
        use.activate(fixture);
    }
    for (const SUse& use : controllers)
    {
        platform::runtime::CInputMapper& mapper =
            SPlatformInputTestAccess::connection(*fixture.runtime, use.view->connection)->mapper();
        platform::runtime::SInputObservation observation;
        observation.device = use.view->connection.value;
        observation.ordinal = 1u;
        observation.kind = platform::runtime::EObservationKind::snapshot;
        observation.baseline = true;
        mapper.device(observation.device);
        TEST_EXPECT(ctx, (mapper.submit(observation) == platform::runtime::EInputAdmission::accepted));
    }
    for (unsigned slice = 1u; slice <= 7u; ++slice)
    {
        SBudgetClock clock;
        SPlatformInputTestAccess::progress_mappers(*fixture.runtime, { &clock, &SBudgetClock::read }, 1u);
        for (const SUse& use : controllers)
        {
            const CInputConnection* const connection =
                SPlatformInputTestAccess::connection(*fixture.runtime, use.view->connection);
            TEST_EXPECT(ctx, (connection->mapper().pending() == (slice < 7u)));
        }
    }
}

void mapper_runtime_integration(TTestContext& ctx)
{
    using platform::runtime::EInputAdmission;
    using platform::runtime::EObservationKind;
    using platform::runtime::SInputObservation;
    SFixture fixture{ ctx, false };
    const CAssetId source = fixture.schema_source(1500u);
    const std::string held = R"("held":{"declaration":{"id":7,"kind":"digital_state"}})";
    const std::size_t action = fixture.source.find(held);
    TEST_EXPECT(ctx, (action != std::string::npos));
    fixture.source.replace(action, held.size(), R"("held":{"declaration":{"id":7,"kind":"pulse"}})");
    const std::string regular = R"("activation":"regular")";
    for (std::size_t position = fixture.source.find(regular); position != std::string::npos; position = fixture.source.find(regular))
    {
        fixture.source.replace(position, regular.size(), R"("activation":"start_press")");
    }
    const std::uint64_t install = fixture.submit(ECommand::install_configuration, SInstallConfiguration{ source });
    for (unsigned step = 0u; !installation_token(fixture, install).value && (step < 20000u); ++step) fixture.step();
    const SInstallationToken token = installation_token(fixture, install);
    TEST_EXPECT(ctx, token.value);
    const std::uint64_t window = fixture.window();
    const std::uint64_t acquisition = fixture.submit(ECommand::acquire_desktop, SAcquireDesktop{ { window }, token, 3u, 4u });
    fixture.step();
    CInputConnection* connection = SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::desktop);
    TEST_EXPECT(ctx, (connection && !connection->mapper().prepared() && !fixture.prepared(acquisition).borrow.value));
    const std::uint64_t busy = fixture.submit(ECommand::retire_configuration, SRetireConfiguration{ token });
    fixture.step();
    TEST_EXPECT(ctx, (fixture.terminal(busy) == EServiceStatus::busy));
    SUse desktop, controller;
    desktop.acquisition = acquisition;
    for (unsigned step = 0u; !fixture.prepared(acquisition).borrow.value && (step < 16u); ++step) fixture.step();
    desktop.borrow = fixture.prepared(acquisition);
    TEST_EXPECT(ctx, desktop.borrow.view.descriptor);
    if (!desktop.borrow.view.descriptor) return;
    desktop.view = static_cast<const SInputEndpointV4*>(desktop.borrow.view.descriptor);
    TEST_EXPECT(ctx, desktop.reader.install(*desktop.view, fixture.client.instance));
    desktop.activate(fixture);
    if (!controller.acquire(fixture, EConnection::controller, false, token, 8u, 4u)) return;
    controller.activate(fixture);
    CInputConnection& pad = *SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::controller);
    const auto settle = [&]() noexcept
    {
        for (unsigned step = 0u; (connection->mapper().pending() || pad.mapper().pending()) && (step < 100u); ++step)
        {
            fixture.step();
        }
        TEST_EXPECT(ctx, (!connection->mapper().pending() && !pad.mapper().pending()));
    };
    SInputObservation key, stick;
    key.device = 11u;
    stick.device = 22u;
    fixture.runtime->input_device(controller.view->connection, stick.device);
    fixture.step();
    controller.drain(fixture);
    controller.acknowledge(fixture);
    key.ordinal = stick.ordinal = 1u;
    key.time_ns = stick.time_ns = 100u;
    key.baseline = stick.baseline = true;
    key.kind = stick.kind = EObservationKind::snapshot;
    key.count = stick.count = 1u;
    key.controls[0].control = 1u;
    stick.controls[0].control = 270u;
    TEST_EXPECT(ctx, (fixture.runtime->input_observation(desktop.view->connection, key) == EInputAdmission::accepted));
    TEST_EXPECT(ctx, (fixture.runtime->input_observation(controller.view->connection, stick) == EInputAdmission::accepted));
    fixture.step();
    TEST_EXPECT(ctx, (connection->mapper().pending() && !pad.mapper().pending() && fixture.progress.work_pending));
    settle();
    key.baseline = stick.baseline = false;
    ++key.ordinal;
    ++stick.ordinal;
    key.controls[0].x = stick.controls[0].x = 1.0f;
    TEST_EXPECT(ctx, (fixture.runtime->input_observation(desktop.view->connection, key) == EInputAdmission::accepted));
    TEST_EXPECT(ctx, (fixture.runtime->input_observation(controller.view->connection, stick) == EInputAdmission::accepted));
    fixture.step();
    desktop.drain(fixture);
    controller.drain(fixture);
    TEST_EXPECT(ctx, ((controller.records == 1u) && (desktop.records > 0u) && ((desktop.records + controller.records) <= 64u)));
    TEST_EXPECT(ctx, (fixture.runtime->input_observation(desktop.view->connection, key) == EInputAdmission::busy));
    TEST_EXPECT(ctx, fixture.restrictions.begin_invocation(fixture.provider.instance, true));
    fixture.runtime->enter_modal(false);
    const std::uint64_t desktop_generation = connection->snapshot().action_generation;
    const std::uint64_t controller_generation = pad.snapshot().action_generation;
    fixture.runtime->enter_modal(true);
    fixture.runtime->leave_modal(false);
    fixture.runtime->input_focus(false);
    fixture.runtime->leave_modal(true);
    TEST_EXPECT(ctx, ((connection->snapshot().action_generation == desktop_generation) &&
        (pad.snapshot().action_generation == controller_generation)));
    TEST_EXPECT(ctx, fixture.restrictions.end_invocation());
    fixture.step();
    desktop.drain(fixture);
    controller.drain(fixture);
    desktop.acknowledge(fixture);
    controller.acknowledge(fixture);
    TEST_EXPECT(ctx, (!connection->mapper().pending() && !pad.mapper().pending()));
    const unsigned desktop_before = desktop.records, pad_before = controller.records;
    for (const float value : { 0.0f, 1.0f })
    {
        key.controls[0].x = stick.controls[0].x = value;
        ++key.ordinal;
        ++stick.ordinal;
        TEST_EXPECT(ctx, (fixture.runtime->input_observation(desktop.view->connection, key) == EInputAdmission::accepted));
        TEST_EXPECT(ctx, (fixture.runtime->input_observation(controller.view->connection, stick) == EInputAdmission::accepted));
        settle();
    }
    fixture.runtime->input_focus(true);
    ++key.ordinal;
    ++stick.ordinal;
    TEST_EXPECT(ctx, (fixture.runtime->input_observation(desktop.view->connection, key) == EInputAdmission::accepted));
    TEST_EXPECT(ctx, (fixture.runtime->input_observation(controller.view->connection, stick) == EInputAdmission::accepted));
    settle();
    desktop.drain(fixture);
    controller.drain(fixture);
    TEST_EXPECT(ctx, ((desktop.records == desktop_before) && (controller.records == pad_before)));
    key.controls[0].x = 0.0f;
    ++key.ordinal;
    TEST_EXPECT(ctx, (fixture.runtime->input_observation(desktop.view->connection, key) == EInputAdmission::accepted));
    settle();
    key.controls[0].x = 1.0f;
    ++key.ordinal;
    TEST_EXPECT(ctx, (fixture.runtime->input_observation(desktop.view->connection, key) == EInputAdmission::accepted));
    const std::uint64_t committed = connection->snapshot().committed;
    fixture.expect_failure = true;
    fixture.native.fail_dispatch = true;
    SPlatformInputTestAccess::late_dispatch(*fixture.runtime);
    fixture.step();
    fixture.native.fail_dispatch = false;
    TEST_EXPECT(ctx, ((connection->snapshot().phase == EPhase::closing) &&
        (fixture.native.committed_at_failure >= committed) &&
        (connection->snapshot().committed == fixture.native.committed_at_failure)));
    TEST_EXPECT(ctx, (fixture.runtime->input_observation(desktop.view->connection, key) == EInputAdmission::closed));
}

void installation_lifecycle(TTestContext& ctx)
{
    SFixture fixture{ ctx, false };
    const CAssetId source = fixture.schema_source(300u);
    const std::uint64_t request = fixture.submit(ECommand::install_configuration, SInstallConfiguration{ source });
    fixture.step();
    const std::uint64_t competing = fixture.submit(ECommand::install_configuration, SInstallConfiguration{ source });
    fixture.step();
    TEST_EXPECT(ctx, (fixture.terminal(competing) == EServiceStatus::busy));
    TEST_EXPECT(ctx, (!fixture.host_request_count && !fixture.schema_releases));
    TEST_EXPECT(ctx, !installation_token(fixture, request).value);
    fixture.hold_release = true;
    for (unsigned iteration = 0u; !fixture.host_request_count && (iteration < 10000u); ++iteration) fixture.step();
    TEST_EXPECT(ctx, (fixture.host_request_count == 1u));
    TEST_EXPECT(ctx, !installation_token(fixture, request).value);
    fixture.hold_release = false;
    fixture.completion_busy = true;
    fixture.step();
    TEST_EXPECT(ctx, ((fixture.schema_releases == 1u) && !installation_token(fixture, request).value));
    fixture.completion_busy = false;
    fixture.step();
    const SInstallationToken token = installation_token(fixture, request);
    TEST_EXPECT(ctx, token.value);
    TEST_EXPECT(ctx, (fixture.terminal(request) == EServiceStatus::success));
    //  Cancellation after the durable commit cannot revoke the published resource.
    fixture.router.cancel_request(fixture.client, { fixture.route, { request } });
    fixture.step();
    const std::uint64_t acquire = fixture.submit(ECommand::acquire_controller, SAcquireController{ token, 0u, 8u, 4u }, true);
    fixture.step();
    for (unsigned turn = 0u; (turn < 10000u) && !fixture.prepared(acquire).borrow.value; ++turn) fixture.step();
    const SPreparedServiceBorrow borrowed = fixture.prepared(acquire);
    TEST_EXPECT(ctx, borrowed.view.descriptor);
    const std::uint64_t busy = fixture.submit(ECommand::retire_configuration, SRetireConfiguration{ token });
    fixture.step();
    TEST_EXPECT(ctx, (fixture.terminal(busy) == EServiceStatus::busy));
    fixture.release(borrowed, true);
    fixture.step();
    fixture.step();
    const std::uint64_t retire = fixture.submit(ECommand::retire_configuration, SRetireConfiguration{ token }, true);
    fixture.step();
    fixture.step();
    TEST_EXPECT(ctx, (fixture.terminal(retire) == EServiceStatus::success));
    const std::uint64_t stale = fixture.submit(ECommand::acquire_controller, SAcquireController{ token, 0u, 8u, 4u });
    fixture.step();
    TEST_EXPECT(ctx, (fixture.terminal(stale) == EServiceStatus::invalid_request));
}

void installation_admission_and_owner(TTestContext& ctx)
{
    SFixture fixture{ ctx, false };
    const CAssetId source = fixture.schema_source();
    SInstallationToken first;
    for (unsigned index = 0u; index < 8u; ++index)
    {
        const std::uint64_t request = fixture.submit(ECommand::install_configuration, SInstallConfiguration{ source });
        for (unsigned iteration = 0u; (iteration < 10000u) && !installation_token(fixture, request).value; ++iteration) fixture.step();
        const SInstallationToken token = installation_token(fixture, request);
        TEST_EXPECT(ctx, token.value);
        if (!index) first = token;
    }
    const std::uint64_t busy = fixture.submit(ECommand::install_configuration, SInstallConfiguration{ source });
    fixture.step();
    TEST_EXPECT(ctx, (fixture.terminal(busy) == EServiceStatus::busy));
    fixture.client.phase = host::EClientPhase::stopped;
    fixture.router.retire_client(fixture.client);
    fixture.step();
    const std::uint64_t retire = fixture.submit(ECommand::retire_configuration, SRetireConfiguration{ first }, true);
    fixture.step();
    fixture.step();
    TEST_EXPECT(ctx, (fixture.terminal(retire) == EServiceStatus::success));
}

void installation_conditioning_failure(TTestContext& ctx)
{
    for (const EAssetStatus status : { EAssetStatus::allocation_failed, EAssetStatus::conditioning_failed })
    {
        SFixture fixture{ ctx, false };
        const CAssetId source = fixture.schema_source();
        fixture.schema_status = status;
        const std::uint64_t request = fixture.submit(ECommand::install_configuration, SInstallConfiguration{ source });
        for (unsigned step = 0u; step < 4u; ++step) fixture.step();
        const EServiceStatus expected = (status == EAssetStatus::allocation_failed) ? EServiceStatus::allocation_failed : EServiceStatus::invalid_request;
        TEST_EXPECT(ctx, (fixture.terminal(request) == expected));
        TEST_EXPECT(ctx, (!fixture.schema_releases && !installation_token(fixture, request).value));
    }
}

void installation_cancellation(TTestContext& ctx)
{
    for (unsigned phase = 0u; phase < 4u; ++phase)
    {
        SFixture fixture{ ctx, false };
        const CAssetId source = fixture.schema_source(100u);
        fixture.hold_schema = (phase == 0u);
        fixture.hold_release = (phase == 2u);
        fixture.completion_busy = (phase == 3u);
        const std::uint64_t request = fixture.submit(ECommand::install_configuration, SInstallConfiguration{ source });
        fixture.step();
        if (phase >= 1u) fixture.step();
        if (phase >= 2u)
        {
            for (unsigned iteration = 0u; (iteration < 10000u) &&
                (fixture.hold_release ? !fixture.host_request_count : !fixture.schema_releases); ++iteration)
            {
                fixture.step();
            }
        }
        fixture.router.cancel_request(fixture.client, { fixture.route, { request } });
        fixture.completion_busy = false;
        fixture.step();
        fixture.hold_schema = fixture.hold_release = false;
        for (unsigned iteration = 0u; iteration < 1000u; ++iteration) fixture.step();
        TEST_EXPECT(ctx, (fixture.terminal(request) == EServiceStatus::cancelled));
        TEST_EXPECT(ctx, (!installation_token(fixture, request).value && (fixture.schema_requests == 1u) && (fixture.schema_releases == 1u)));
        const std::uint64_t retry = fixture.submit(ECommand::install_configuration, SInstallConfiguration{ source });
        for (unsigned iteration = 0u; (iteration < 10000u) && !installation_token(fixture, retry).value; ++iteration) fixture.step();
        TEST_EXPECT(ctx, installation_token(fixture, retry).value);
    }
    SFixture fixture{ ctx, false };
    const CAssetId source = fixture.schema_source();
    fixture.post_busy = true;
    const std::uint64_t request = fixture.submit(ECommand::install_configuration, SInstallConfiguration{ source });
    fixture.step();
    fixture.clock.time += 5000000000u;
    fixture.step();
    fixture.step();
    // Submission has queued even while the simulated Host defers admission.
    fixture.post_busy = false;
    for (unsigned turn = 0u; (turn < 1000u) && (fixture.terminal(request) == EServiceStatus::unavailable); ++turn) fixture.step();
    for (unsigned turn = 0u; (turn < 1000u) && !fixture.schema_releases; ++turn) fixture.step();
    TEST_EXPECT(ctx, ((fixture.terminal(request) == EServiceStatus::timed_out) &&
        (fixture.schema_requests == 1u) && (fixture.schema_releases == 1u)));
}

void installation_shutdown_retention(TTestContext& ctx)
{
    const auto stop = [&](SFixture& fixture)
    {
        fixture.router.close_provider_admission(fixture.provider);
        TEST_EXPECT(ctx, fixture.restrictions.begin_invocation(fixture.provider.instance, true));
        modules::SInvocation invocation;
        invocation.event = modules::EExecutionEvent::stop;
        invocation.notification.stop_reason = modules::EExecutionStop::shutdown;
        fixture.invoke(invocation, fixture.progress);
        TEST_EXPECT(ctx, fixture.restrictions.end_invocation());
        TEST_EXPECT(ctx, !fixture.progress.work_complete);
    };
    // Accepted preparation and release obligations survive closed admission.
    // Neither a consumer stop nor its cancelled installation outcome frees the
    // Platform configuration while the conditioned descriptor is still borrowed.
    for (const bool late_schema : { true, false })
    {
        SFixture fixture{ ctx, false };
        const CAssetId source = fixture.schema_source(100u);
        fixture.hold_schema = late_schema;
        fixture.hold_release = true;
        const std::uint64_t request = fixture.submit(ECommand::install_configuration, SInstallConfiguration{ source });
        for (unsigned turn = 0u; (turn < 10000u) &&
            (!fixture.host_request_count || (!late_schema && !fixture.schema_requests)); ++turn)
        {
            fixture.step();
        }
        TEST_EXPECT(ctx, (fixture.host_request_count == 1u));
        TEST_EXPECT(ctx, (fixture.schema_requests == (late_schema ? 0u : 1u)));
        stop(fixture);
        const std::uint64_t refused = fixture.submit(ECommand::install_configuration, SInstallConfiguration{ source });
        fixture.step();
        TEST_EXPECT(ctx, (fixture.terminal(refused) == EServiceStatus::closing));
        fixture.hold_schema = false;
        for (unsigned turn = 0u; turn < 12u; ++turn)
        {
            fixture.step();
            TEST_EXPECT(ctx, (SPlatformInputTestAccess::preparing(*fixture.runtime) &&
                (SPlatformInputTestAccess::configuration_storage(*fixture.runtime) == 1u) &&
                !fixture.runtime->stopped() && !fixture.progress.work_complete));
        }
        TEST_EXPECT(ctx, ((fixture.schema_requests == 1u) && !fixture.schema_releases &&
            (fixture.host_request_count == 1u) && !installation_token(fixture, request).value));
        fixture.hold_release = false;
        for (unsigned turn = 0u; (turn < 10000u) && !fixture.runtime->stopped(); ++turn)
        {
            fixture.step();
        }
        TEST_EXPECT(ctx, ((fixture.schema_releases == 1u) && fixture.runtime->stopped() &&
            fixture.progress.work_complete && !SPlatformInputTestAccess::configuration_storage(*fixture.runtime)));
        TEST_EXPECT(ctx, (fixture.terminal(request) == EServiceStatus::closing));
    }
    SFixture fixture{ ctx, false };
    const CAssetId source = fixture.schema_source(100u);
    const std::uint64_t request = fixture.submit(ECommand::install_configuration, SInstallConfiguration{ source });
    for (unsigned turn = 0u; (turn < 10000u) && !installation_token(fixture, request).value; ++turn)
    {
        fixture.step();
    }
    const SInstallationToken installation = installation_token(fixture, request);
    TEST_EXPECT(ctx, installation.value);
    SUse use;
    if (!use.acquire(fixture, EConnection::controller, false, installation, 8u, 4u))
    {
        return;
    }
    use.activate(fixture);
    stop(fixture);
    for (unsigned turn = 0u; turn < 12u; ++turn)
    {
        fixture.step();
        TEST_EXPECT(ctx, (SPlatformInputTestAccess::configuration_used(*fixture.runtime, installation) &&
            (SPlatformInputTestAccess::configuration_storage(*fixture.runtime) == 1u) &&
            !fixture.router.provider_borrows_retired(fixture.provider) && !fixture.runtime->stopped() &&
            !fixture.progress.work_complete));
    }
    // Relinquish local access before Host quiescence. With no dispatch time left,
    // storage retirement remains runnable but cannot claim work_complete merely
    // because the input user has now gone.
    use.reader.close();
    use.view = nullptr;
    fixture.invocation_budget = 0u;
    fixture.release(use.borrow);
    for (unsigned turn = 0u; (turn < 1000u) &&
        SPlatformInputTestAccess::configuration_used(*fixture.runtime, installation); ++turn)
    {
        fixture.step();
    }
    TEST_EXPECT(ctx, !SPlatformInputTestAccess::configuration_used(*fixture.runtime, installation));
    TEST_EXPECT(ctx, ((SPlatformInputTestAccess::configuration_storage(*fixture.runtime) == 1u) &&
        !fixture.runtime->stopped() && !fixture.progress.work_complete && fixture.progress.work_pending));
    fixture.invocation_budget = 2000000u;
    for (unsigned turn = 0u; (turn < 10000u) && !fixture.runtime->stopped(); ++turn)
    {
        fixture.step();
    }
    TEST_EXPECT(ctx, (fixture.runtime->stopped() && fixture.progress.work_complete &&
        fixture.router.provider_borrows_retired(fixture.provider) &&
        !SPlatformInputTestAccess::configuration_storage(*fixture.runtime)));
}

#if MV_PLATFORM_LINUX
void x11_commit_turns(TTestContext& ctx, platform::native::SX11Input& input)
{
    using namespace platform::native;
    SFixture fixture{ ctx, true, SNative::desktop_adapter() };
    SUse desktop;
    if (!desktop.acquire(fixture, EConnection::desktop))
    {
        return;
    }
    desktop.activate(fixture);
    for (unsigned turn = 0u; turn < 8u; ++turn) fixture.step();
    CInputConnection& connection = *SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::desktop);
    const SSetCapture acquire{ desktop.view->connection, connection.snapshot().transition, connection.snapshot().action_generation };
    const std::uint64_t grant = fixture.submit(ECommand::set_capture, acquire);
    fixture.step();
    TEST_EXPECT(ctx, (fixture.terminal(grant) == EServiceStatus::success));
    const auto target = [&](const std::uint64_t value)
    {
        const std::uint64_t request = fixture.submit(ECommand::enable_text,
            STextTarget{ desktop.view->connection, connection.snapshot().transition, value });
        fixture.step();
        TEST_EXPECT(ctx, (fixture.terminal(request) == EServiceStatus::success));
        desktop.drain(fixture);
        desktop.acknowledge(fixture);
        for (unsigned turn = 0u; turn < 8u; ++turn) fixture.step();
        TEST_EXPECT(ctx, fixture.runtime->desktop_text_enabled());
    };
    target(7u);
    SWindow window;
    window.runtime = &*fixture.runtime;
    window.x11.client = 17u;
    input.opcode = 131u;
    input.keyboard = 3u;
    SX11Keyboard& keys = input.keys;
    std::memset(keys.held, 0, sizeof(keys.held));
    keys.reset(fixture.runtime->desktop_text_epoch());
    platform::runtime::SInputObservation baseline;
    keys.baseline(window.desktop, baseline);
    xcb_input_key_press_event_t event{};
    event.response_type = XCB_GE_GENERIC;
    event.extension = input.opcode;
    event.deviceid = input.keyboard;
    event.event = window.x11.client;
    event.length = (sizeof(event) - sizeof(xcb_ge_generic_event_t)) >> 2u;
    const auto key = [&](const unsigned control, const bool down, const bool repeat = false)
    {
        event.event_type = down ? XCB_INPUT_KEY_PRESS : XCB_INPUT_KEY_RELEASE;
        event.detail = keys.codes[control];
        event.flags = repeat ? XCB_INPUT_KEY_EVENT_FLAGS_KEY_REPEAT : 0u;
        TEST_EXPECT(ctx, input.event(window, &event, nullptr));
    };
    key(1u, true, true);
    TEST_EXPECT(ctx, (!window.desktop.keys[1u] && !keys.commit.pending() &&
        (xkb_compose_state_get_status(keys.compose) == XKB_COMPOSE_NOTHING)));
    key(1u, true);
    key(1u, false);
    key(2u, true);
    TEST_EXPECT(ctx, (keys.commit.count == 2u));
    input.drain(window);
    TEST_EXPECT(ctx, (keys.commit.pending() && (keys.commit.next == 1u)));
    fixture.step();
    desktop.drain(fixture);
    TEST_EXPECT(ctx, (desktop.records == 1u));
    target(8u);
    input.drain(window);
    TEST_EXPECT(ctx, !keys.commit.pending());
    key(2u, false);
    key(1u, true);
    key(1u, false);
    key(2u, true);
    if (keys.commit.pending()) input.drain(window);
    if (keys.commit.pending()) input.drain(window);
    fixture.step();
    desktop.drain(fixture);
    TEST_EXPECT(ctx, (desktop.records == 3u));

    //  Queue both sides of an XI millisecond wrap before mapping. Public
    //  timestamps must use awake time at ingress, even if service is later.
    input.pointer = 2u;
    event.deviceid = input.pointer;
    event.detail = 1u;
    constexpr std::uint64_t awake[]{ 12345678901u, 12345678999u };
    for (unsigned index = 0u; index < 2u; ++index)
    {
        event.event_type = index ? XCB_INPUT_BUTTON_RELEASE : XCB_INPUT_BUTTON_PRESS;
        event.time = index ? 0u : UINT32_MAX;
        fixture.clock.time = awake[index];
        TEST_EXPECT(ctx, input.event(window, &event, nullptr));
    }
    fixture.clock.time += 1000u;
    fixture.step();
    std::uint64_t sequence{};
    unsigned received{};
    for (unsigned attempt = 0u; (attempt < 16u) && (received < 2u); ++attempt)
    {
        SInputEvent record;
        const EInputRead result = desktop.reader.next(record);
        if (result == EInputRead::progress) continue;
        TEST_EXPECT(ctx, (result == EInputRead::record));
        if (result != EInputRead::record) break;
        TEST_EXPECT(ctx, ((desktop.reader.validate(record) == EInputValidation::current) &&
            (record.stream == k_actions) && (record.action.kind == EActionKind::button) &&
            (record.action.sequence > sequence) && (record.action.time_ns == awake[received])));
        sequence = record.action.sequence;
        ++received;
    }
    TEST_EXPECT(ctx, (received == 2u));
    const std::uint64_t generation = connection.snapshot().text_generation;
    fixture.runtime->desktop_text_overflow();
    TEST_EXPECT(ctx, ((connection.snapshot().text_loss == 1u) && (connection.snapshot().text_generation == (generation + 1u)) &&
        (connection.snapshot().pending == k_text) && (connection.snapshot().capture_grant == grant) && fixture.native.captured));
}

void x11_keyboard(TTestContext& ctx)
{
    using namespace platform::native;
    using namespace platform::runtime::input_control;
    SX11Input input;
    input.context = xkb_context_new(XKB_CONTEXT_NO_ENVIRONMENT_NAMES);
    TEST_EXPECT(ctx, input.context);
    if (!input.context) return;
    const xkb_rule_names names{ "evdev", "pc105", "us,de", "", "" };
    input.keymap = xkb_keymap_new_from_names(input.context, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
    SX11Keyboard& keys = input.keys;
    bool changed{};
    if (!input.keymap || !keys.install(xkb_state_new(input.keymap), changed))
    {
        TEST_EXPECT(ctx, false);
        input.release();
        return;
    }
    TEST_EXPECT(ctx, (!changed && (keys.codes[1u] == 38u) && (keys.positions[29u] == 25u) && keys.codes[105u]));
    const unsigned a = keys.codes[1u], y = keys.codes[25u], q = keys.codes[17u];
    const auto translate = [&](const unsigned key, const unsigned expected)
    {
        TEST_EXPECT(ctx, (keys.translate(key) == ECommit::ready));
        TEST_EXPECT(ctx, (expected ? ((keys.commit.count == 1u) && (keys.commit.scalars[0] == expected)) : !keys.commit.pending()));
        keys.commit.next = keys.commit.count;
    };
    //  No Compose table. Physical positions remain fixed across layout changes.
    translate(y, 'y');
    xkb_state_update_mask(keys.translation, 0u, 0u, 0u, 0u, 0u, 1u);
    translate(y, 'z');
    xkb_state_update_mask(keys.translation, 0u, 0u, 2u, 0u, 0u, 1u);
    translate(y, 'Z');
    xkb_state_update_mask(keys.translation, 128u, 0u, 0u, 0u, 0u, 1u);
    translate(q, '@');
    xkb_state_update_mask(keys.translation, 132u, 0u, 0u, 0u, 0u, 1u);
    translate(q, 0u);
    SDesktop desktop;
    platform::runtime::SInputObservation baseline;
    keys.held[a >> 3u] = static_cast<std::uint8_t>(1u << (a & 7u));
    keys.baseline(desktop, baseline);
    TEST_EXPECT(ctx, (desktop.known[1u] && desktop.keys[1u] && (baseline.controls[0].x == 1.0f)));
    const auto physical = [&](const unsigned control, const bool down, const bool repeat = false)
    {
        platform::runtime::SDesktopTransaction transaction;
        keys.physical(desktop, keys.codes[control], down, repeat, transaction);
        return transaction;
    };
    TEST_EXPECT(ctx, !physical(k_backspace, true, true).count);
    TEST_EXPECT(ctx, !physical(k_backspace, true).controls[0].repeat);
    TEST_EXPECT(ctx, physical(k_backspace, true, true).controls[0].repeat);
    TEST_EXPECT(ctx, (physical(k_left_ctrl, true).raw_count == 1u));
    const auto alt = physical(k_right_alt, true);
    TEST_EXPECT(ctx, ((alt.raw_count == 1u) && (alt.raw[0].kind == EActionKind::modifiers) &&
        desktop.keys[k_alt_graph] && desktop.keys[k_either_ctrl] && desktop.keys[k_right_alt]));
    TEST_EXPECT(ctx, (physical(k_right_alt, false).raw_count && !desktop.keys[k_alt_graph] && desktop.keys[k_left_ctrl]));
    const xkb_rule_names replacement{ "evdev", "pc105", "us", "", "" };
    xkb_keymap* const map = xkb_keymap_new_from_names(input.context, &replacement, XKB_KEYMAP_COMPILE_NO_FLAGS);
    desktop.buttons[0] = desktop.buttons_known[0] = true;
    TEST_EXPECT(ctx, (map && keys.install(xkb_state_new(map), changed) && !changed));
    xkb_keymap_unref(map);
    platform::runtime::SDesktopTransaction refresh;
    TEST_EXPECT(ctx, (keys.reconcile(desktop, refresh) && !refresh.count && desktop.keys[1u] &&
        desktop.keys[k_left_ctrl] && desktop.buttons[0]));
    keys.codes[1u] = 0u;
    TEST_EXPECT(ctx, (keys.reconcile(desktop, refresh) && (refresh.count == 1u) &&
        refresh.controls[0].reconcile && !desktop.known[1u] && desktop.buttons[0]));
    keys.codes[1u] = static_cast<std::uint8_t>(a);
    translate(keys.codes[k_enter], 0u);
    translate(keys.codes[k_backspace], 0u);
    translate(keys.codes[k_keypad_enter], 0u);

    static constexpr char source[] = "<a> <b> : \"xy\"\n";
    xkb_compose_table* const table = xkb_compose_table_new_from_buffer(input.context, source, (sizeof(source) - 1u),
        "C", XKB_COMPOSE_FORMAT_TEXT_V1, XKB_COMPOSE_COMPILE_NO_FLAGS);
    if (table)
    {
        keys.compose = xkb_compose_state_new(table, XKB_COMPOSE_STATE_NO_FLAGS);
        xkb_compose_table_unref(table);
    }
    TEST_EXPECT(ctx, keys.compose);
    if (keys.compose)
    {
        keys.reset(3u);
        translate(a, 0u);
        translate(q, 'q');
        translate(a, 0u);
        keys.reset(4u);
        translate(keys.codes[2u], 'b');
        translate(a, 0u);
        TEST_EXPECT(ctx, ((keys.translate(keys.codes[2u]) == ECommit::ready) && (keys.commit.epoch == 4u) &&
            (keys.commit.count == 2u) && (keys.commit.scalars[0] == 'x') && (keys.commit.scalars[1] == 'y')));
    }
    if (keys.compose) x11_commit_turns(ctx, input);
    SX11Commit& commit = keys.commit;
    std::memcpy(commit.bytes, "a\xf0\x9f\x98\x80", 5u);
    TEST_EXPECT(ctx, ((commit.validate(5, 5u) == ECommit::ready) && (commit.count == 2u) &&
        (commit.scalars[1] == 0x1f600u)));
    TEST_EXPECT(ctx, ((commit.validate(4, 5u) == ECommit::malformed) && !commit.pending()));
    std::memcpy(commit.bytes, "a\xc0\xaf", 3u);
    TEST_EXPECT(ctx, ((commit.validate(3, 5u) == ECommit::malformed) && !commit.pending()));
    std::memcpy(commit.bytes, "\xed\xa0\x80", 3u);
    TEST_EXPECT(ctx, ((commit.validate(3, 5u) == ECommit::malformed) && !commit.pending()));
    TEST_EXPECT(ctx, ((commit.validate(257, 5u) == ECommit::overflow) && !commit.pending()));
    input.release();
}

struct SHierarchyPacket
{
    xcb_input_hierarchy_event_t event{};
    xcb_input_hierarchy_info_t device{};
};

void x11_pointer_query(TTestContext& ctx)
{
    using namespace platform::native;
    //  Seven class headers at reply word offsets 8, 23, 34, 45, 56,
    //  67 and 73. All payloads and the trailing words are synthetic.
    struct SClasses
    {
        xcb_input_button_class_t buttons{};
        std::uint32_t mask{};
        xcb_atom_t labels[12]{};
        xcb_input_valuator_class_t values[4]{};
        xcb_input_scroll_class_t scroll[2]{};
    };
    static_assert(sizeof(SClasses) == (71u << 2u));

    struct SQuery
    {
        xcb_input_xi_query_device_reply_t reply{};
        xcb_input_xi_device_info_t info{};
        char name[20]{};
        SClasses classes;
        std::uint32_t tail[3]{};
    };
    static_assert(offsetof(SQuery, classes) == (sizeof(xcb_input_xi_query_device_reply_t) + (8u << 2u)));

    SQuery query;
    query.reply.num_infos = 1u;
    query.info.deviceid = 2u;
    query.info.type = XCB_INPUT_DEVICE_TYPE_MASTER_POINTER;
    query.info.attachment = 3u;
    query.info.enabled = 1u;
    query.info.name_len = sizeof(query.name);
    query.info.num_classes = 7u;
    SClasses& classes = query.classes;
    classes.buttons = { XCB_INPUT_DEVICE_CLASS_TYPE_BUTTON, 15u, 13u, 12u };
    for (unsigned i = 0u; i < 4u; ++i)
    {
        xcb_input_valuator_class_t& value = classes.values[i];
        value.type = XCB_INPUT_DEVICE_CLASS_TYPE_VALUATOR;
        value.sourceid = 13u;
        value.len = 11u;
        value.number = i;
    }
    for (unsigned i = 0u; i < 2u; ++i)
    {
        xcb_input_scroll_class_t& axis = classes.scroll[i];
        axis.type = XCB_INPUT_DEVICE_CLASS_TYPE_SCROLL;
        axis.sourceid = 13u;
        axis.len = 6u;
        axis.number = 2u + i;
        axis.scroll_type = i ? XCB_INPUT_SCROLL_TYPE_HORIZONTAL : XCB_INPUT_SCROLL_TYPE_VERTICAL;
        axis.increment.integral = 1;
    }
    for (const unsigned words : { 79u, 81u })
    {
        SX11Pointer mouse;
        query.reply.length = words;
        TEST_EXPECT(ctx, mouse.initial(&query));
        const SX11Scroll& axes = mouse.sources[13];
        TEST_EXPECT(ctx, ((axes.horizontal.increment == 1.0) && (axes.horizontal.number == 3u) &&
            (axes.vertical.increment == 1.0) && (axes.vertical.number == 2u) &&
            !axes.horizontal.known && !axes.vertical.known));
    }
    SX11Pointer mouse;
    for (const unsigned words : { 7u, 78u, 80u, 82u })
    {
        query.reply.length = words;
        TEST_EXPECT(ctx, !mouse.initial(&query));
    }
    query.reply.length = 81u;
    query.reply.num_infos = 2u;
    TEST_EXPECT(ctx, !mouse.initial(&query));
    query.reply.num_infos = 1u;
    query.info.type = XCB_INPUT_DEVICE_TYPE_MASTER_KEYBOARD;
    TEST_EXPECT(ctx, !mouse.initial(&query));
    query.info.type = XCB_INPUT_DEVICE_TYPE_MASTER_POINTER;
    for (unsigned i = 0u; i < 2u; ++i)
    {
        query.tail[i] = i ? 0x01000000u : 1u;
        TEST_EXPECT(ctx, !mouse.initial(&query));
        query.tail[i] = 0u;
    }
    //  DeviceChanged has no query padding, even with a detached source.
    TEST_EXPECT(ctx, !mouse.classes(0u, &classes, 7u, 73u, false));
    TEST_EXPECT(ctx, !mouse.classes(13u, &classes, 7u, 73u, true));
    query.info.num_classes = 8u;
    TEST_EXPECT(ctx, !mouse.initial(&query));
    query.info.num_classes = 7u;
    for (const unsigned length : { 0u, 1u, 5u, 9u })
    {
        classes.scroll[1].len = length;
        TEST_EXPECT(ctx, !mouse.initial(&query));
    }
}

void x11_pointer(TTestContext& ctx)
{
    using namespace platform::native;
    using namespace platform::runtime::input_control;
    struct SClasses
    {
        xcb_input_valuator_class_t value{};
        xcb_input_scroll_class_t horizontal{}, vertical{};
    };

    struct SPacket
    {
        xcb_input_key_press_event_t event{};
        std::uint32_t buttons{}, axes[2]{};
        xcb_input_fp3232_t values[3]{};
    };

    SClasses classes;
    classes.horizontal.type = XCB_INPUT_DEVICE_CLASS_TYPE_SCROLL;
    classes.horizontal.len = sizeof(classes.horizontal) >> 2u;
    classes.horizontal.number = 35u;
    classes.horizontal.increment = { -2, 0u };
    classes.horizontal.scroll_type = XCB_INPUT_SCROLL_TYPE_HORIZONTAL;
    classes.vertical = classes.horizontal;
    classes.vertical.number = 3u;
    classes.vertical.increment = { 0, 0x80000000u };
    classes.vertical.scroll_type = XCB_INPUT_SCROLL_TYPE_VERTICAL;
    classes.value.type = XCB_INPUT_DEVICE_CLASS_TYPE_VALUATOR;
    classes.value.len = sizeof(classes.value) >> 2u;
    classes.value.number = 3u;
    classes.value.value = { -1, 0x80000000u };
    constexpr unsigned words = sizeof(classes) >> 2u;
    SX11Pointer mouse;
    TEST_EXPECT(ctx, !mouse.classes(7u, &classes, 3u, (words - 1u), true));
    TEST_EXPECT(ctx, mouse.classes(7u, &classes, 3u, words, true));
    SWindow window;
    window.x11.client = 17u;
    SPacket packet;
    auto& event = packet.event;
    event.sourceid = 7u;
    event.event_type = XCB_INPUT_MOTION;
    event.event_x = -98304;
    event.event_y = 81920;
    event.buttons_len = 1u;
    event.valuators_len = 2u;
    event.length = (sizeof(packet) - sizeof(xcb_ge_generic_event_t)) >> 2u;
    packet.buttons = 1u << 8u;
    packet.axes[0] = 9u;
    packet.axes[1] = 8u;
    packet.values[0].integral = 100;
    packet.values[1] = { -1, 0x40000000u };
    packet.values[2].integral = 10;
    window.desktop.known[k_left_ctrl] = window.desktop.keys[k_left_ctrl] = true;
    const auto observe = [&]()
    {
        platform::runtime::SDesktopTransaction transaction;
        mouse.observe(window.desktop, &packet, transaction);
        return transaction;
    };
    const auto wheel = [&](const float x, const float y)
    {
        const auto transaction = observe();
        SWheelInput value;
        std::memcpy(&value, transaction.raw[0].payload, sizeof(value));
        TEST_EXPECT(ctx, ((transaction.raw_count == 1u) && (transaction.raw[0].kind == EActionKind::wheel) &&
            (transaction.raw[0].subject == k_mouse_wheel) && (value.horizontal == x) && (value.vertical == y) &&
            (value.x == -1.5f) && (value.y == 1.25f) && (value.state.buttons == 8u) &&
            (value.state.buttons_known == k_button_mask) && (value.state.modifiers == 4u)));
        TEST_EXPECT(ctx, ((transaction.count >= 2u) && (transaction.controls[transaction.count - 2u].control == k_mouse_position) &&
            (transaction.controls[transaction.count - 1u].control == k_mouse_wheel)));
    };
    wheel(0.0f, 0.5f);
    packet.values[1].frac = 0x80000000u;
    packet.values[2].frac = 0x80000000u;
    wheel(-0.25f, -0.5f);
    TEST_EXPECT(ctx, (observe().raw[0].kind == EActionKind::pointer));
    event.sourceid = 8u;
    TEST_EXPECT(ctx, mouse.classes(8u, &classes, 3u, words, false));
    packet.values[2].integral = 100;
    TEST_EXPECT(ctx, (observe().raw[0].kind == EActionKind::pointer));
    event.sourceid = 7u;
    packet.values[2].integral = 11;
    wheel(-0.5f, 0.0f);
    xcb_input_enter_event_t enter{};
    enter.event = window.x11.client;
    enter.deviceid = 2u;
    enter.length = (sizeof(enter) - sizeof(xcb_ge_generic_event_t)) >> 2u;
    TEST_EXPECT(ctx, mouse.crossing(window, &enter, 2u));
    packet.values[2].integral = 88;
    TEST_EXPECT(ctx, (observe().raw[0].kind == EActionKind::pointer));
    enter.mode = XCB_INPUT_NOTIFY_MODE_GRAB;
    TEST_EXPECT(ctx, mouse.crossing(window, &enter, 2u));
    packet.values[2].integral = 72;
    TEST_EXPECT(ctx, (observe().raw[0].kind == EActionKind::pointer));
    enter.mode = XCB_INPUT_NOTIFY_MODE_UNGRAB;
    TEST_EXPECT(ctx, mouse.crossing(window, &enter, 2u));
    packet.values[2].integral = 88;
    TEST_EXPECT(ctx, (observe().raw[0].kind == EActionKind::pointer));
    window.capture = ECaptureOperation::held;
    TEST_EXPECT(ctx, mouse.crossing(window, &enter, 2u));
    packet.values[2].integral = 89;
    wheel(-0.5f, 0.0f);
    event.event_type = XCB_INPUT_BUTTON_PRESS;
    event.flags = XCB_INPUT_POINTER_EVENT_FLAGS_POINTER_EMULATED;
    event.detail = 4u;
    TEST_EXPECT(ctx, !observe().count);
    classes.vertical.increment = {};
    TEST_EXPECT(ctx, mouse.classes(7u, &classes, 3u, words, true));
    wheel(0.0f, 1.0f);
    event.detail = 5u;
    wheel(0.0f, -1.0f);
    event.detail = 6u;
    TEST_EXPECT(ctx, !observe().count);
    event.flags = 0u;
    wheel(-1.0f, 0.0f);
    event.detail = 7u;
    wheel(1.0f, 0.0f);
    event.event_type = XCB_INPUT_BUTTON_RELEASE;
    TEST_EXPECT(ctx, !observe().count);
    for (unsigned i = 0u; i < 5u; ++i)
    {
        packet.buttons = 0u;
        event.event_type = XCB_INPUT_BUTTON_PRESS;
        event.detail = k_x11_buttons[i];
        const auto button = observe();
        SButtonInput value;
        std::memcpy(&value, button.raw[0].payload, sizeof(value));
        TEST_EXPECT(ctx, ((button.raw[0].kind == EActionKind::button) &&
            (button.raw[0].subject == (k_first_mouse_button + i)) && (value.state.buttons == (1u << i))));
        event.event_type = XCB_INPUT_BUTTON_RELEASE;
        packet.buttons = 1u << event.detail;
        const auto release = observe();
        std::memcpy(&value, release.raw[0].payload, sizeof(value));
        TEST_EXPECT(ctx, (!value.state.buttons && (release.controls[0].x == 0.0f)));
    }

    SHierarchyPacket removal;
    removal.event.length = sizeof(removal.device) >> 2u;
    removal.event.num_infos = 1u;
    removal.device.deviceid = 7u;
    removal.device.flags = XCB_INPUT_HIERARCHY_MASK_SLAVE_REMOVED;
    bool replaced{};
    TEST_EXPECT(ctx, (mouse.hierarchy(&removal, 2u, 3u, replaced) && !replaced &&
        !mouse.sources[7].horizontal.increment && mouse.sources[8].horizontal.increment));
    removal.device.deviceid = 3u;
    removal.device.flags = XCB_INPUT_HIERARCHY_MASK_MASTER_REMOVED;
    TEST_EXPECT(ctx, (mouse.hierarchy(&removal, 2u, 3u, replaced) && replaced));
    ++removal.event.num_infos;
    TEST_EXPECT(ctx, !mouse.hierarchy(&removal, 2u, 3u, replaced));
}

void x11_ordering(TTestContext& ctx)
{
    using namespace platform::native;
    TEST_EXPECT(ctx, (x11_before(UINT32_MAX, 0u) && !x11_before(0u, UINT32_MAX) && !x11_before(1u, 1u)));
    TEST_EXPECT(ctx, (!x11_yield(0u, 500u, 500u) && x11_yield(1u, 500u, 500u)));
    TEST_EXPECT(ctx, (!x11_yield(63u, 499u, 500u) && x11_yield(64u, 499u, 500u)));

    SX11Focus focus;
    TEST_EXPECT(ctx, !focus.interrupt(false, XCB_NOTIFY_MODE_NORMAL, XCB_NOTIFY_DETAIL_POINTER));
    TEST_EXPECT(ctx, focus.eligible(true, true));
    TEST_EXPECT(ctx, focus.interrupt(false, XCB_NOTIFY_MODE_GRAB, XCB_NOTIFY_DETAIL_NONLINEAR));
    focus.stale = false;
    TEST_EXPECT(ctx, !focus.eligible(true, true));
    TEST_EXPECT(ctx, focus.interrupt(true, XCB_NOTIFY_MODE_WHILE_GRABBED, XCB_NOTIFY_DETAIL_ANCESTOR));
    TEST_EXPECT(ctx, !focus.interrupt(true, XCB_NOTIFY_MODE_UNGRAB, XCB_NOTIFY_DETAIL_NONLINEAR));
    TEST_EXPECT(ctx, !focus.eligible(true, true));
    focus.stale = false;
    TEST_EXPECT(ctx, (focus.eligible(true, true) && !focus.eligible(false, true) && !focus.eligible(true, false)));
    TEST_EXPECT(ctx, focus.interrupt(false, XCB_NOTIFY_MODE_NORMAL, XCB_NOTIFY_DETAIL_ANCESTOR));
    TEST_EXPECT(ctx, !focus.eligible(true, true));

    SFixture fixture{ ctx };
    SWindow window;
    window.runtime = &*fixture.runtime;
    window.x11.client = 17u;
    window.x11.root = 9u;
    SX11Input input;
    input.opcode = 131u;
    input.keyboard = 3u;
    input.pointer = 2u;
    struct SDeviceChange
    {
        xcb_input_device_changed_event_t event{};
        xcb_input_scroll_class_t axis{};
    };

    SDeviceChange change;
    change.event.response_type = XCB_GE_GENERIC;
    change.event.extension = input.opcode;
    change.event.event_type = XCB_INPUT_DEVICE_CHANGED;
    change.event.deviceid = input.pointer;
    change.event.sourceid = 7u;
    change.event.num_classes = 1u;
    change.event.length = sizeof(change.axis) >> 2u;
    change.axis.len = change.event.length;
    change.axis.type = XCB_INPUT_DEVICE_CLASS_TYPE_SCROLL;
    change.axis.scroll_type = XCB_INPUT_SCROLL_TYPE_VERTICAL;
    change.axis.increment.integral = 2;
    input.selection_fence = true;
    input.xi_selection = 0u;
    change.event.full_sequence = UINT32_MAX;
    TEST_EXPECT(ctx, (input.event(window, &change, nullptr) && !input.mouse.sources[7].vertical.increment));
    change.event.full_sequence = 0u;
    TEST_EXPECT(ctx, (input.event(window, &change, nullptr) && (input.mouse.sources[7].vertical.increment == 2.0)));
    //  A detached master can report default classes with no active source.
    change.event.sourceid = 0u;
    change.event.num_classes = 0u;
    change.event.length = 0u;
    input.mouse.sources[7].vertical.known = true;
    TEST_EXPECT(ctx, (input.event(window, &change, nullptr) && !input.mouse.sources[7].vertical.known));
    input.sample = { 5u, UINT32_MAX, 0u, true };
    xcb_input_key_press_event_t event{};
    event.response_type = XCB_GE_GENERIC;
    event.extension = input.opcode;
    event.detail = 38u;
    event.event_type = XCB_INPUT_MOTION;
    event.deviceid = input.pointer;
    event.root = window.x11.root;
    event.event = window.x11.client;
    event.length = (sizeof(event) - sizeof(xcb_ge_generic_event_t)) >> 2u;
    event.full_sequence = UINT32_MAX;
    TEST_EXPECT(ctx, (input.event(window, &event, nullptr) && input.sample.valid(5u)));
    event.event_type = XCB_INPUT_KEY_PRESS;
    TEST_EXPECT(ctx, (input.event(window, &event, nullptr) && input.sample.valid(5u)));
    event.deviceid = input.keyboard;
    event.flags = XCB_INPUT_KEY_EVENT_FLAGS_KEY_REPEAT;
    TEST_EXPECT(ctx, (input.event(window, &event, nullptr) && input.sample.valid(5u)));
    event.flags = 0u;
    event.full_sequence = 0u;
    TEST_EXPECT(ctx, (input.event(window, &event, nullptr) && input.sample.valid(5u)));
    event.full_sequence = UINT32_MAX;
    event.valuators_len = 1u;
    TEST_EXPECT(ctx, !input.event(window, &event, nullptr));
    event.valuators_len = 0u;
    TEST_EXPECT(ctx, (input.event(window, &event, nullptr) && !input.sample.valid(5u)));
    input.sample = { 5u, 1u, 2u, true };
    TEST_EXPECT(ctx, (input.event(window, &event, nullptr) && input.sample.valid(5u) && !input.sample.valid(6u)));
    input.sample = { 6u, 0u, 3u, false };
    event.full_sequence = 2u;
    TEST_EXPECT(ctx, (input.event(window, &event, nullptr) && input.sample.valid(6u)));
}
#endif

void quiet_desktop_socket(TTestContext& ctx)
{
    static const platform::native::SWindowAdapter adapter{
        &SNative::create, &SNative::sample_dispatch, &SNative::destroy, nullptr, &SNative::readable, true };
    SFixture fixture{ ctx, true, adapter };
    fixture.native.preparation = EServiceStatus::success;
    SUse desktop;
    if (!desktop.acquire(fixture, EConnection::desktop)) return;
    desktop.ready(fixture);
    desktop.drain(fixture);
    fixture.step();
    TEST_EXPECT(ctx, (!fixture.native.samples && !fixture.progress.work_pending));
    desktop.acknowledge(fixture);
    fixture.step();
    TEST_EXPECT(ctx, ((fixture.native.samples == 1u) && !fixture.progress.work_pending));
    fixture.runtime->input_focus(false);
    fixture.native.reply = true;
    fixture.step();
    TEST_EXPECT(ctx, (fixture.runtime->desktop_needs_baseline() && !fixture.progress.work_pending));
    fixture.runtime->input_focus(true);
    fixture.step();
    desktop.drain(fixture);
    desktop.acknowledge(fixture);
    fixture.step();
    TEST_EXPECT(ctx, ((fixture.native.samples == 2u) && !fixture.progress.work_pending));
    fixture.native.reply = true;
    for (unsigned turn = 0u; turn < 8u; ++turn) fixture.step();
    TEST_EXPECT(ctx, (!fixture.runtime->desktop_needs_baseline() && !fixture.progress.work_pending));
    CInputConnection& connection = *SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::desktop);
    const std::uint64_t request = fixture.submit(ECommand::enable_text,
        STextTarget{ desktop.view->connection, connection.snapshot().transition, 7u });
    fixture.step();
    TEST_EXPECT(ctx, (fixture.terminal(request) == EServiceStatus::success));
    desktop.drain(fixture);
    desktop.acknowledge(fixture);
    fixture.step();
    TEST_EXPECT(ctx, ((fixture.native.samples == 3u) && !fixture.progress.work_pending &&
        !fixture.runtime->desktop_needs_baseline() && fixture.runtime->desktop_text_pending()));
    fixture.native.reply = true;
    for (unsigned turn = 0u; turn < 8u; ++turn) fixture.step();
    TEST_EXPECT(ctx, ((fixture.native.samples == 3u) && !fixture.progress.work_pending && !connection.snapshot().ingress_pending));
}

void deferred_desktop(TTestContext& ctx)
{
    static const platform::native::SWindowAdapter adapter{
        &SNative::create, &SNative::prepare_dispatch, &SNative::destroy, nullptr, nullptr, true };
    platform::runtime::SInputPlan plan;
    for (unsigned i = 0u; i < (8u << platform::runtime::k_input_page_shift); ++i)
    {
        TEST_EXPECT(ctx, plan.bindings.push({}));
    }
    SFixture fixture{ ctx, true, adapter };
    SPlatformInputTestAccess::desktop_plan(*fixture.runtime, plan);
    const std::uint64_t token = fixture.window();
    unsigned retired{};
    for (const EServiceStatus result : { EServiceStatus::unsupported, EServiceStatus::native_failure, EServiceStatus::timed_out })
    {
        fixture.native.preparation = EServiceStatus::busy;
        const std::uint64_t request = fixture.submit(ECommand::acquire_desktop, SAcquireDesktop{ { token }, { 1u }, 1u, 1u });
        for (unsigned i = 0u; i < 64u; ++i) fixture.step();
        TEST_EXPECT(ctx, !fixture.prepared(request).borrow.value);
        TEST_EXPECT(ctx, (!fixture.progress.work_pending && (fixture.progress.next_wake_ns == 5000000000u)));
        fixture.clock.time += 3000000000u;
        fixture.step();
        TEST_EXPECT(ctx, (!fixture.progress.work_pending && (fixture.progress.next_wake_ns == 2000000000u)));
        SPlatformInputTestAccess::late_dispatch(*fixture.runtime);
        if (result == EServiceStatus::timed_out) fixture.clock.time += 2000000001u;
        else fixture.native.preparation = result;
        fixture.step();
        for (unsigned i = 0u; (i < 64u) && SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::desktop); ++i)
        {
            TEST_EXPECT(ctx, fixture.progress.work_pending);
            fixture.step();
        }
        TEST_EXPECT(ctx, !SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::desktop));
        ++retired;
        TEST_EXPECT(ctx, (fixture.terminal(request) == result));
        TEST_EXPECT(ctx, !fixture.prepared(request).borrow.value);
        TEST_EXPECT(ctx, ((fixture.native.retired == retired) && !fixture.native.destroyed));
    }
    fixture.native.preparation = EServiceStatus::success;
    SUse desktop;
    if (desktop.acquire(fixture, EConnection::desktop, false, {}, 1u, 1u, k_default_device, token))
    {
        TEST_EXPECT(ctx, (fixture.progress.next_wake_ns == 5000000000u));
        desktop.ready(fixture);
        TEST_EXPECT(ctx, (fixture.progress.next_wake_ns == 5000000000u));
        fixture.clock.time += 5000000001u;
        fixture.step();
        fixture.step();
        TEST_EXPECT(ctx, (fixture.terminal(desktop.acquisition) == EServiceStatus::timed_out));
        TEST_EXPECT(ctx, (!fixture.progress.work_pending && (fixture.native.retired == retired)));
    }
}

void native_freeze_focus_loss(TTestContext& ctx)
{
    SFixture fixture{ ctx, true, SNative::desktop_adapter() };
    SUse desktop;
    if (!desktop.acquire(fixture, EConnection::desktop)) return;
    desktop.activate(fixture);
    for (unsigned step = 0u; step < 12u; ++step) fixture.step();
    CInputConnection& connection = *SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::desktop);
    input_host::SFreezeProgress progress;
    const auto freeze = [&](const bool native = true)
    {
        return platform::runtime::SInputAcceptanceAccess::freeze_idle(*fixture.runtime, progress, native);
    };
    TEST_EXPECT(ctx, (freeze() && freeze(false)));
    const auto settle = [&]
    {
        for (unsigned step = 0u; step < 12u; ++step)
        {
            fixture.step();
            desktop.drain(fixture);
            SBoundaryReady ready;
            if (desktop.reader.boundary_ready(ready)) desktop.acknowledge(fixture);
        }
    };
    // The same real eligibility transition as ending observation in another app.
    fixture.runtime->input_focus(false);
    TEST_EXPECT(ctx, !freeze()); // Its cancellation boundary has not settled.
    settle();
    TEST_EXPECT(ctx, (freeze() && !freeze(false) && !progress.eligible.load() &&
        (progress.cutover.load() == k_desktop) && (progress.ingress.load() == 1u) &&
        !progress.desktop_runnable.load() && !progress.desktop_queued.load()));
    const std::uint32_t cutover = progress.cutover.load();
    TEST_EXPECT(ctx, (connection.snapshot().ingress_pending == cutover));
    const std::uint64_t epoch = fixture.runtime->desktop_epoch();
    TEST_EXPECT(ctx, (freeze() && (fixture.runtime->desktop_epoch() == epoch) &&
        (connection.snapshot().ingress_pending == cutover)));
    // Strict refusal still applies to mismatched ingress, baseline work and
    // unread output, even while the dormant cutover exemption otherwise holds.
    connection.ingress(k_actions);
    TEST_EXPECT(ctx, !freeze());
    connection.ingress(cutover);
    connection.source_baseline_pending = true;
    TEST_EXPECT(ctx, (!freeze() && (progress.baselines.load() == 1u)));
    connection.source_baseline_pending = false;
    connection.source_baseline_inflight = true;
    TEST_EXPECT(ctx, !freeze());
    connection.source_baseline_inflight = false;
    TEST_EXPECT(ctx, (post_action(connection, action()) == EInputPost::published));
    TEST_EXPECT(ctx, (!freeze() && (progress.actions.load() == 1u)));
    desktop.drain(fixture);
    TEST_EXPECT(ctx, freeze());

    platform::runtime::SDesktopTransaction key;
    key.count = key.raw_count = 1u;
    key.controls[0].control = 1u;
    key.controls[0].x = 1.0f;
    key.raw[0] = action();
    key.raw[0].kind = EActionKind::pointer;
    const unsigned suppressed_records = desktop.records;
    const platform::runtime::SInputObservation baseline;
    fixture.runtime->desktop_observation(key);
    fixture.runtime->desktop_quiet(baseline, fixture.runtime->desktop_epoch());
    settle();
    TEST_EXPECT(ctx, ((desktop.records == suppressed_records) && freeze() &&
        (connection.snapshot().ingress_pending == cutover)));

    fixture.runtime->input_focus(true);
    TEST_EXPECT(ctx, (!freeze() && progress.eligible.load() &&
        (connection.snapshot().ingress_pending == k_desktop)));
    // No fabricated quiet point: the real adapter must supply the baseline.
    fixture.runtime->desktop_quiet(baseline, fixture.runtime->desktop_epoch());
    TEST_EXPECT(ctx, (!freeze() && progress.desktop_baseline.load()));
    settle();
    TEST_EXPECT(ctx, (freeze() && freeze(false) && !connection.snapshot().ingress_pending));
    const unsigned records = desktop.records;
    fixture.runtime->desktop_observation(key);
    TEST_EXPECT(ctx, (!freeze() && progress.desktop_queued.load()));
    settle();
    TEST_EXPECT(ctx, (desktop.records > records));
    key.controls[0].x = 0.0f;
    fixture.runtime->desktop_observation(key);
    settle();
    TEST_EXPECT(ctx, (freeze() && freeze(false)));
    // Source-loss retention and a real context boundary must not be disguised
    // as an ordinary dormant focus cutover.
    connection.history_loss();
    TEST_EXPECT(ctx, !freeze());
}

void capture_authority(TTestContext& ctx)
{
    SFixture fixture{ ctx, true, SNative::desktop_adapter() };
    SUse desktop;
    TEST_EXPECT(ctx, desktop.acquire(fixture, EConnection::desktop));
    desktop.activate(fixture);
    for (std::uint32_t step = 0u; step < 12u; ++step) fixture.step();
    CInputConnection& connection = *SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::desktop);
    TEST_EXPECT(ctx, !connection.snapshot().ingress_pending);
    const SSetCapture acquire{ desktop.view->connection, connection.snapshot().transition, connection.snapshot().action_generation };
    const std::uint64_t grant = fixture.submit(ECommand::set_capture, acquire);
    fixture.step();
    TEST_EXPECT(ctx, ((fixture.terminal(grant) == EServiceStatus::success) && fixture.native.captured &&
        (connection.snapshot().capture_grant == grant)));
    const std::uint64_t stale = fixture.submit(ECommand::release_capture,
        SReleaseCapture{ desktop.view->connection, acquire.transition, (grant + 1u) });
    fixture.step();
    TEST_EXPECT(ctx, ((fixture.terminal(stale) == EServiceStatus::stale) && fixture.native.captured));
    const std::uint64_t text_generation = connection.snapshot().text_generation;
    fixture.native.captured = false;
    fixture.runtime->desktop_capture_lost();
    TEST_EXPECT(ctx, (!connection.snapshot().capture_grant && (connection.snapshot().capture_revocations == 1u) &&
        (connection.snapshot().capture_reason == ECaptureReason::lost) &&
        (connection.snapshot().text_generation == text_generation) &&
        (connection.snapshot().pending == k_actions)));
    desktop.drain(fixture);
    fixture.step();
    desktop.drain(fixture);
    desktop.acknowledge(fixture);
    for (std::uint32_t step = 0u; step < 12u; ++step) fixture.step();
    const std::uint64_t old = fixture.submit(ECommand::set_capture, acquire);
    fixture.step();
    TEST_EXPECT(ctx, (fixture.terminal(old) == EServiceStatus::stale));
    fixture.native.revoke_during_capture = true;
    const std::uint64_t reentrant = fixture.submit(ECommand::set_capture,
        SSetCapture{ desktop.view->connection, connection.snapshot().transition, connection.snapshot().action_generation });
    fixture.step();
    TEST_EXPECT(ctx, ((fixture.terminal(reentrant) == EServiceStatus::stale) &&
        !connection.snapshot().capture_grant && !fixture.native.captured));
}

void desktop_early_return(TTestContext& ctx)
{
    SFixture fixture{ ctx, true, SNative::desktop_adapter() };
    const SAcquireDesktop acquire{ { fixture.window() }, { 1u }, 1u, 1u };
    fixture.invocation_budget = 0u;
    const std::uint64_t cancelled = fixture.submit(ECommand::acquire_desktop, acquire);
    fixture.step();
    fixture.router.cancel_request(fixture.client, { fixture.route, { cancelled } });
    fixture.step();
    fixture.invocation_budget = 2000000u;
    fixture.step();
    TEST_EXPECT(ctx, ((fixture.terminal(cancelled) == EServiceStatus::cancelled) &&
        !SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::desktop)));

    fixture.defer_offer = true;
    const std::uint64_t request = fixture.submit(ECommand::acquire_desktop, acquire);
    for (unsigned turn = 0u; (turn < 128u) && !fixture.offer_held; ++turn) fixture.step();
    const SPreparedServiceBorrow prepared = fixture.prepared(request);
    TEST_EXPECT(ctx, (fixture.offer_held && prepared.borrow.value));
    fixture.release(prepared);
    for (unsigned turn = 0u; turn < 32u; ++turn) fixture.step();
    TEST_EXPECT(ctx, (fixture.early_quiet && !fixture.offer_held &&
        !SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::desktop)));
}

void deferred_capture(TTestContext& ctx)
{
    enum class ECase { release, loss, focus, replacement, revoke, close, cancel, disconnect, failed_release };

    for (const ECase scenario : { ECase::release, ECase::loss, ECase::focus, ECase::replacement,
        ECase::revoke, ECase::close, ECase::cancel, ECase::disconnect, ECase::failed_release })
    {
        SFixture fixture{ ctx, true, SNative::capture_adapter() };
        SNative& native = fixture.native;
        native.preparation = EServiceStatus::success;
        const std::uint64_t creator = fixture.sequence;
        SUse desktop;
        if (!desktop.acquire(fixture, EConnection::desktop))
        {
            return;
        }
        desktop.activate(fixture);
        const auto pump = [&fixture]()
        {
            for (unsigned turn = 0u; turn < 8u; ++turn) fixture.step();
        };
        pump();
        CInputConnection& connection = *SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::desktop);
        const SInputSnapshot& state = connection.snapshot();
        const SSetCapture acquire{ desktop.view->connection, state.transition, state.action_generation };
        if (scenario == ECase::release)
        {
            const std::uint64_t denied = fixture.submit(ECommand::set_capture, acquire);
            pump();
            native.deny_grab = native.reply = true;
            pump();
            TEST_EXPECT(ctx, ((fixture.terminal(denied) == EServiceStatus::native_failure) && !state.capture_grant &&
                (state.phase == EPhase::active) && !native.releases));
            native.deny_grab = false;
        }
        const std::uint64_t grant = fixture.submit(ECommand::set_capture, acquire);
        pump();
        const unsigned grabs = native.grabs;
        const std::uint64_t overlap = fixture.submit(ECommand::set_capture, acquire);
        pump();
        TEST_EXPECT(ctx, (grabs && (native.grabs == grabs) && !state.capture_grant &&
            (fixture.terminal(grant) == EServiceStatus::unavailable) && (fixture.terminal(overlap) == EServiceStatus::busy)));
        if (scenario == ECase::disconnect)
        {
            fixture.expect_failure = native.fail_dispatch = true;
            pump();
            TEST_EXPECT(ctx, (fixture.terminal(grant) == EServiceStatus::native_failure));
            continue;
        }
        if (scenario == ECase::focus) fixture.runtime->input_focus(false);
        if (scenario == ECase::replacement) fixture.runtime->desktop_discontinuity();
        if (scenario == ECase::close)
        {
            desktop.reader.close();
            fixture.release(desktop.borrow);
            pump();
        }
        if (scenario == ECase::cancel)
        {
            fixture.router.cancel_request(fixture.client, { fixture.route, { grant } });
            pump();
        }
        if (scenario == ECase::release)
        {
            const std::uint64_t generation = state.text_generation;
            const std::uint64_t enable = fixture.submit(ECommand::enable_text,
                STextTarget{ acquire.connection, acquire.transition, 7u });
            pump();
            TEST_EXPECT(ctx, ((fixture.terminal(enable) == EServiceStatus::success) &&
                (state.text_generation == (generation + 1u)) && (state.pending == k_text) && !state.capture_grant));
        }
        native.reply = true;
        pump();
        if ((scenario == ECase::focus) || (scenario == ECase::replacement) ||
            (scenario == ECase::close) || (scenario == ECase::cancel))
        {
            const bool cancelled = scenario == ECase::cancel;
            TEST_EXPECT(ctx, (native.captured && (native.releases == 1u) && !native.retired &&
                (fixture.terminal(grant) == (cancelled ? EServiceStatus::cancelled : EServiceStatus::unavailable)) &&
                SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::desktop)));
            if (cancelled)
            {
                //  The router can report cancellation immediately. The
                //  provider still owns cleanup until the fence completes.
                const std::uint64_t retry = fixture.submit(ECommand::set_capture, acquire);
                pump();
                TEST_EXPECT(ctx, ((fixture.terminal(retry) == EServiceStatus::busy) && (native.grabs == grabs)));
            }
            native.reply = true;
            pump();
            TEST_EXPECT(ctx, (!native.captured && (fixture.terminal(grant) ==
                (cancelled ? EServiceStatus::cancelled : EServiceStatus::stale))));
            if (scenario == ECase::close)
            {
                TEST_EXPECT(ctx, ((native.retired == 1u) && !SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::desktop)));
            }
            else
            {
                const std::uint64_t expected = cancelled ? acquire.action_generation : (acquire.action_generation + 1u);
                TEST_EXPECT(ctx, (!state.capture_grant && (state.action_generation == expected)));
            }
            continue;
        }
        TEST_EXPECT(ctx, ((fixture.terminal(grant) == EServiceStatus::success) && native.captured && (state.capture_grant == grant)));
        if (scenario == ECase::release)
        {
            TEST_EXPECT(ctx, (state.pending == k_text));
            desktop.drain(fixture);
            desktop.acknowledge(fixture);
            pump();
            TEST_EXPECT(ctx, (!state.pending && !state.ingress_pending && (state.capture_grant == grant)));
        }
        if (scenario == ECase::revoke)
        {
            fixture.runtime->desktop_discontinuity();
            pump();
            TEST_EXPECT(ctx, (!state.capture_grant && native.captured && (native.releases == 1u) &&
                (state.capture_revocations == 1u)));
            native.reply = true;
            pump();
            TEST_EXPECT(ctx, (!native.captured && (state.action_generation == (acquire.action_generation + 1u)) &&
                (state.capture_revocations == 1u) && (native.grabs == grabs)));
            continue;
        }
        if (scenario == ECase::loss)
        {
            const std::uint64_t text_generation = state.text_generation;
            native.captured = false;
            fixture.runtime->desktop_capture_lost();
            pump();
            TEST_EXPECT(ctx, (!state.capture_grant && (state.capture_reason == ECaptureReason::lost) &&
                (state.pending == k_actions) && (state.text_generation == text_generation) && !native.releases));
            continue;
        }
        const std::uint64_t stale = fixture.submit(ECommand::release_capture,
            SReleaseCapture{ acquire.connection, acquire.transition, (grant + 1u) });
        pump();
        TEST_EXPECT(ctx, ((fixture.terminal(stale) == EServiceStatus::stale) && (state.capture_grant == grant) && !native.releases));
        const std::uint64_t release = fixture.submit(ECommand::release_capture,
            SReleaseCapture{ acquire.connection, acquire.transition, grant });
        pump();
        TEST_EXPECT(ctx, (!state.capture_grant && native.captured && (native.releases == 1u) &&
            (fixture.terminal(release) == EServiceStatus::unavailable)));
        fixture.expect_failure = native.fail_release = (scenario == ECase::failed_release);
        native.reply = true;
        pump();
        TEST_EXPECT(ctx, ((native.captured == native.fail_release) &&
            (fixture.terminal(release) == (native.fail_release ? EServiceStatus::native_failure : EServiceStatus::success))));
        if (native.fail_release)
        {
            desktop.reader.close();
            fixture.release(desktop.borrow);
            pump();
            TEST_EXPECT(ctx, (native.captured && !native.retired && !native.destroyed &&
                !SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::desktop) &&
                (SPlatformInputTestAccess::capture(*fixture.runtime) == platform::native::ECaptureOperation::failed)));
            fixture.release(fixture.prepared(creator), false, true);
            pump();
            TEST_EXPECT(ctx, (!native.captured && (native.destroyed == 1u)));
        }
    }
}

void capture_failure_cleanup(TTestContext& ctx)
{
    for (const bool release_failure : { false, true })
    {
        SFixture fixture{ ctx, true, SNative::desktop_adapter() };
        SUse desktop;
        TEST_EXPECT(ctx, desktop.acquire(fixture, EConnection::desktop));
        desktop.activate(fixture);
        for (std::uint32_t step = 0u; step < 12u; ++step) fixture.step();
        CInputConnection& connection = *SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::desktop);
        if (!release_failure) SInputPublicationTestAccess::revision(SPlatformInputTestAccess::publication(connection), 0xfffffffeu);
        const std::uint64_t grant = fixture.submit(ECommand::set_capture,
            SSetCapture{ desktop.view->connection, connection.snapshot().transition, connection.snapshot().action_generation });
        fixture.step();
        if (!release_failure)
        {
            TEST_EXPECT(ctx, ((fixture.terminal(grant) == EServiceStatus::delivery_failed) &&
                !fixture.native.captured && !connection.snapshot().capture_grant));
        }
        else
        {
            TEST_EXPECT(ctx, (fixture.terminal(grant) == EServiceStatus::success));
            fixture.expect_failure = true;
            fixture.native.fail_release = true;
            desktop.reader.close();
            fixture.release(desktop.borrow);
            fixture.step();
            TEST_EXPECT(ctx, (fixture.native.captured && SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::desktop)));
            fixture.native.fail_release = false;
            for (std::uint32_t step = 0u; step < 12u; ++step) fixture.step();
            TEST_EXPECT(ctx, (!fixture.native.captured && !SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::desktop)));
        }
    }
}

struct SCatalogue
{
    SPreparedServiceBorrow borrow;
    const SControllerCatalogueV1* view{};
    bool acquire(SFixture& fixture)
    {
        const std::uint64_t request = fixture.submit(static_cast<std::uint16_t>(ECommand::acquire_catalogue), nullptr, 0u);
        for (unsigned step = 0u; !fixture.prepared(request).borrow.value && (step < 16u); ++step) fixture.step();
        borrow = fixture.prepared(request);
        if (!borrow.view.descriptor) return false;
        view = static_cast<const SControllerCatalogueV1*>(borrow.view.descriptor);
        const ServiceNotificationRegistered registered = fixture.registration(borrow);
        (void)fixture.submit(ECommand::catalogue_ready, SCatalogueReady{ borrow.borrow, registered.registration, { request } });
        fixture.step();
        TEST_EXPECT(fixture.tests, (fixture.terminal(request) == EServiceStatus::success));
        return true;
    }
};

static void controller_settle(SFixture& fixture, SUse& use)
{
    for (unsigned step = 0u; step < 12u; ++step) fixture.step();
    use.drain(fixture);
    SBoundaryReady ready;
    if (use.reader.boundary_ready(ready)) use.acknowledge(fixture);
    for (unsigned step = 0u; step < 12u; ++step) fixture.step();
}

#if MV_PLATFORM_LINUX
//==============================================================================
//  Linux discovery through the native adapter and shared catalogue
//==============================================================================

static SCatalogueSnapshot evdev_scan(SFixture& fixture, const SCatalogue& catalogue, const bool later = true)
{
    if (later) fixture.clock.time += 500000000u;
    const platform::native::SControllers& source = SPlatformInputTestAccess::controllers(*fixture.runtime);
    fixture.step();
    for (unsigned step = 0u; source.work_pending && (step < 32u); ++step) fixture.step();
    TEST_EXPECT(fixture.tests, !source.work_pending);
    SCatalogueSnapshot snapshot;
    TEST_EXPECT(fixture.tests, (catalogue.view->state->read(snapshot) == EStateRead::success));
    return snapshot;
}

static void evdev_startup(TTestContext& ctx)
{
    {
        tests::TAllocationFailureFixture allocations;
        allocations.fail_on = 0u;
        memory::CMemoryAllocator allocator{ &allocations, &tests::allocate_with_failure, &tests::deallocate_test_memory };
        memory::CMemoryContext memory{ allocator };
        const tests::TMemoryContextScope scope{ &memory };
        platform::native::SControllers source;
        const platform::native::SControllerAdapter& adapter = platform::native::controller_adapter();
        TEST_EXPECT(ctx, !adapter.initialise(source));
        TEST_EXPECT(ctx, (allocations.failed && (source.error == ENOMEM) && !source.state &&
            source.evdev.is_empty() && !source.work_pending));
        TEST_EXPECT(ctx, (adapter.destroy(source) && !memory.get_live_allocation_count()));
    }
    {
        tests::SEvdevCalls calls{ ctx };
        calls.directory_error = EACCES;
        SFixture fixture{ ctx, true, SNative::adapter(), calls.adapter };
        TEST_EXPECT(ctx, !calls.attempts);
        SCatalogue catalogue;
        TEST_EXPECT(ctx, catalogue.acquire(fixture));
        if (!catalogue.view) return;
        const SCatalogueSnapshot unavailable = evdev_scan(fixture, catalogue, false);
        TEST_EXPECT(ctx, ((unavailable.backend == EControllerBackend::unavailable) && (unavailable.error == EACCES) &&
            !unavailable.count && !SPlatformInputTestAccess::controllers(*fixture.runtime).state));
        SUse unassigned;
        TEST_EXPECT(ctx, unassigned.acquire(fixture, EConnection::controller, false, {}, 1u, 1u, k_unassigned_device));
        TEST_EXPECT(ctx, (calls.attempts == 1u));
    }
    {
        tests::SEvdevCalls calls{ ctx };
        calls.count = 1u;
        calls.next_error = EIO;
        SFixture fixture{ ctx, true, SNative::adapter(), calls.adapter };
        SCatalogue catalogue;
        TEST_EXPECT(ctx, catalogue.acquire(fixture));
        if (!catalogue.view) return;
        const SCatalogueSnapshot failed = evdev_scan(fixture, catalogue, false);
        TEST_EXPECT(ctx, ((failed.backend == EControllerBackend::unavailable) && (failed.error == EIO) &&
            !failed.count && (calls.nodes[0].closes == 1u) && (calls.closed == 1u)));
    }
    {
        //  Stop with ownership of both a directory and an unfinished probe.
        tests::SEvdevCalls calls{ ctx };
        calls.count = 1u;
        calls.range_interrupts = 100000u;
        SFixture fixture{ ctx, true, SNative::adapter(), calls.adapter };
        SCatalogue catalogue;
        TEST_EXPECT(ctx, catalogue.acquire(fixture));
        TEST_EXPECT(ctx, (calls.directory && calls.nodes[0].active && !calls.nodes[0].closes));
    }
}

static void evdev_visibility(TTestContext& ctx)
{
    tests::SEvdevCalls calls{ ctx };
    calls.directory_error = ENOENT;
    SFixture fixture{ ctx, true, SNative::adapter(), calls.adapter };
    SCatalogue catalogue;
    TEST_EXPECT(ctx, catalogue.acquire(fixture));
    if (!catalogue.view) return;
    SCatalogueSnapshot snapshot = evdev_scan(fixture, catalogue, false);
    TEST_EXPECT(ctx, ((snapshot.backend == EControllerBackend::ready) && !snapshot.count && !snapshot.error));
    const std::uint64_t empty_revision = snapshot.revision;
    calls.directory_error = 0;
    fixture.clock.time += 499999999u;
    fixture.step();
    TEST_EXPECT(ctx, ((calls.attempts == 1u) && !SPlatformInputTestAccess::controllers(*fixture.runtime).work_pending));
    ++fixture.clock.time;
    snapshot = evdev_scan(fixture, catalogue, false);
    TEST_EXPECT(ctx, ((snapshot.revision == empty_revision) && (calls.directories == 1u) && (calls.closed == 1u)));

    calls.count = 4u;
    calls.nodes[0].key_bits = "7cdb000000000000 0 0 0 40000000\n"; //  Composite keyboard.
    calls.nodes[1].key_bits = "10000000000 0 0 0 0 0\n"; //  Touch.
    calls.nodes[2].key_bits = "0\n";
    calls.nodes[3].key_bits = "10000 0 0 0 0\n"; //  Mouse.
    snapshot = evdev_scan(fixture, catalogue);
    TEST_EXPECT(ctx, ((snapshot.revision == empty_revision) && !snapshot.error));
    for (unsigned i = 0u; i < calls.count; ++i)
    {
        TEST_EXPECT(ctx, !calls.nodes[i].attempts);
    }

    calls.count = 5u;
    tests::SEvdevNode& pad = calls.nodes[4];
    for (const int error : { EACCES, ENOENT })
    {
        pad.metadata_error = error;
        snapshot = evdev_scan(fixture, catalogue);
        TEST_EXPECT(ctx, ((snapshot.backend == EControllerBackend::ready) && !snapshot.count &&
            (snapshot.error == ENODATA) && !pad.attempts));
    }
    pad.metadata_error = 0;
    pad.wrong_device = true;
    snapshot = evdev_scan(fixture, catalogue);
    TEST_EXPECT(ctx, ((snapshot.error == ENODATA) && !pad.attempts));
    pad.wrong_device = false;
    pad.key_bits = "7cdb000000000000 not-hex 0 0 0\n";
    snapshot = evdev_scan(fixture, catalogue);
    TEST_EXPECT(ctx, ((snapshot.error == ENODATA) && !pad.attempts));

    pad = {};
    pad.open_error = EACCES;
    snapshot = evdev_scan(fixture, catalogue);
    TEST_EXPECT(ctx, ((snapshot.backend == EControllerBackend::ready) && !snapshot.count &&
        (snapshot.error == EACCES) && (pad.attempts == 1u) && !pad.opens));
    const std::uint64_t denied_revision = snapshot.revision;
    for (unsigned i = 0u; i < 8u; ++i) fixture.step();
    TEST_EXPECT(ctx, (pad.attempts == 1u));
    snapshot = evdev_scan(fixture, catalogue);
    TEST_EXPECT(ctx, ((snapshot.revision == denied_revision) && (pad.attempts == 2u)));

    calls.count = 7u;
    calls.nodes[5].metadata_error = EACCES;
    calls.nodes[6].name = "Pad \xc3\xa9\xed\xa0\x80";
    snapshot = evdev_scan(fixture, catalogue);
    TEST_EXPECT(ctx, ((snapshot.count == 1u) && (snapshot.error == EACCES)));
    const platform::native::SControllerInfo* const info = SPlatformInputTestAccess::info(*fixture.runtime, 1u);
    TEST_EXPECT(ctx, (info && (info->vendor == 0x045eu) && (info->product == 0x0b12u) &&
        !std::strcmp(info->name, "Pad \xc3\xa9") && (calls.nodes[6].ranges == 8u)));
    const std::uint64_t first = SPlatformInputTestAccess::device(*fixture.runtime, 1u);
    pad.open_error = 0;
    snapshot = evdev_scan(fixture, catalogue);
    TEST_EXPECT(ctx, ((snapshot.count == 2u) && (snapshot.error == ENODATA) && pad.active));
    calls.nodes[5].metadata_error = 0;
    snapshot = evdev_scan(fixture, catalogue);
    TEST_EXPECT(ctx, ((snapshot.count == 3u) && !snapshot.error && first &&
        (first == SPlatformInputTestAccess::device(*fixture.runtime, 1u)) && (calls.nodes[6].opens == 1u)));
    const std::uint64_t clean_revision = snapshot.revision;
    snapshot = evdev_scan(fixture, catalogue);
    TEST_EXPECT(ctx, ((snapshot.revision == clean_revision) && (pad.opens == 1u) && (pad.clocks == 1u)));
}

static void evdev_probe_access(TTestContext& ctx)
{
    tests::SEvdevCalls calls{ ctx };
    calls.count = 2u;
    tests::SEvdevNode& pad = calls.nodes[0];
    const tests::SEvdevNode& peer = calls.nodes[1];
    pad.open_error = EACCES;
    SFixture fixture{ ctx, true, SNative::adapter(), calls.adapter };
    SCatalogue catalogue;
    TEST_EXPECT(ctx, catalogue.acquire(fixture));
    if (!catalogue.view) return;
    SCatalogueSnapshot snapshot = evdev_scan(fixture, catalogue, false);
    const std::uint64_t token = SPlatformInputTestAccess::device(*fixture.runtime, 1u);
    TEST_EXPECT(ctx, ((snapshot.backend == EControllerBackend::ready) && (snapshot.error == EACCES) &&
        (snapshot.count == 1u) && !pad.opens && !pad.closes && peer.active && token));

    //  The same errno now comes from EVIOCGABS on a successfully opened fd zero.
    pad.open_error = 0;
    pad.range_error = EACCES;
    calls.range_interrupts = 1u;
    snapshot = evdev_scan(fixture, catalogue);
    TEST_EXPECT(ctx, ((snapshot.backend == EControllerBackend::ready) && (snapshot.error == ENODATA) &&
        (snapshot.count == 1u) && !pad.active && (pad.opens == 1u) && (pad.closes == 1u) && !calls.range_interrupts &&
        (SPlatformInputTestAccess::device(*fixture.runtime, 1u) == token)));
    const std::uint64_t revision = snapshot.revision;
    pad.range_error = 0;
    pad.clock_error = EPERM;
    snapshot = evdev_scan(fixture, catalogue);
    TEST_EXPECT(ctx, ((snapshot.error == ENODATA) && (snapshot.revision == revision) &&
        (pad.opens == 2u) && (pad.closes == 2u)));
    pad.clock_error = EIO;
    snapshot = evdev_scan(fixture, catalogue);
    TEST_EXPECT(ctx, ((snapshot.error == EIO) && (pad.opens == 3u) && (pad.closes == 3u)));
    pad.clock_error = 0;
    snapshot = evdev_scan(fixture, catalogue);
    TEST_EXPECT(ctx, ((snapshot.backend == EControllerBackend::ready) && !snapshot.error && (snapshot.count == 2u) &&
        pad.active && (pad.opens == 4u) && (pad.closes == 3u) && peer.active && (peer.opens == 1u) && !peer.closes &&
        (SPlatformInputTestAccess::device(*fixture.runtime, 1u) == token) && SPlatformInputTestAccess::device(*fixture.runtime, 2u)));
}

static void evdev_probe_failures(TTestContext& ctx)
{
    tests::SEvdevCalls calls{ ctx };
    calls.count = 6u;
    calls.nodes[0].mismatch = true;
    calls.nodes[1].clock_error = EINVAL;
    calls.nodes[2].buttons = 0u;
    calls.nodes[3].range_error = ENODEV;
    calls.nodes[4].events = POLLHUP;
    calls.nodes[5].driver = nullptr;
    calls.nodes[5].name = "01234567890123456789012345678901234567890123456789012345678901\xc3\xa9";
    SFixture fixture{ ctx, true, SNative::adapter(), calls.adapter };
    SCatalogue catalogue;
    TEST_EXPECT(ctx, catalogue.acquire(fixture));
    if (!catalogue.view) return;
    const SCatalogueSnapshot snapshot = evdev_scan(fixture, catalogue, false);
    TEST_EXPECT(ctx, ((snapshot.backend == EControllerBackend::ready) && (snapshot.count == 1u) && snapshot.error));
    TEST_EXPECT(ctx, (!calls.nodes[0].clocks && !calls.nodes[1].ranges && !calls.nodes[2].ranges));
    for (unsigned i = 0u; i < 5u; ++i)
    {
        TEST_EXPECT(ctx, ((calls.nodes[i].opens == 1u) && (calls.nodes[i].closes == 1u)));
    }
    const platform::native::SControllerInfo* const info = SPlatformInputTestAccess::info(*fixture.runtime, 1u);
    TEST_EXPECT(ctx, (info && !info->eligible && (std::strlen(info->name) == 62u)));
}

static void evdev_scan_races(TTestContext& ctx)
{
    tests::SEvdevCalls calls{ ctx };
    calls.count = 1u;
    calls.disconnect_at_end = true;
    SFixture fixture{ ctx, true, SNative::adapter(), calls.adapter };
    SCatalogue catalogue;
    TEST_EXPECT(ctx, catalogue.acquire(fixture));
    if (!catalogue.view) return;
    tests::SEvdevNode& node = calls.nodes[0];
    SCatalogueSnapshot snapshot;
    TEST_EXPECT(ctx, (catalogue.view->state->read(snapshot) == EStateRead::success));
    TEST_EXPECT(ctx, ((snapshot.backend == EControllerBackend::ready) && !snapshot.count &&
        (node.opens == 1u) && (node.closes == 1u)));

    //  Spend the dispatch grant on classification. A new character node
    //  occupies the path before open, with the same major and minor numbers.
    node.absent = false;
    calls.advance_on_keys = &fixture.clock.time;
    fixture.clock.time += 500000000u;
    fixture.step();
    TEST_EXPECT(ctx, (!calls.advance_on_keys && calls.directory && (node.attempts == 1u) &&
        SPlatformInputTestAccess::controllers(*fixture.runtime).work_pending));
    ++node.incarnation;
    node.key_bits = "40000000\n";
    snapshot = evdev_scan(fixture, catalogue, false);
    TEST_EXPECT(ctx, ((snapshot.error == ESTALE) && !snapshot.count && (node.attempts == 1u)));
    snapshot = evdev_scan(fixture, catalogue);
    TEST_EXPECT(ctx, (!snapshot.error && !snapshot.count && (node.attempts == 1u)));
}

static void evdev_capacity(TTestContext& ctx)
{
    tests::SEvdevCalls calls{ ctx };
    calls.count = calls.k_nodes;
    calls.interrupted = 100000u;
    SFixture fixture{ ctx, true, SNative::adapter(), calls.adapter };
    SCatalogue catalogue;
    TEST_EXPECT(ctx, catalogue.acquire(fixture));
    if (!catalogue.view) return;
    SCatalogueSnapshot snapshot;
    TEST_EXPECT(ctx, (catalogue.view->state->read(snapshot) == EStateRead::success));
    TEST_EXPECT(ctx, ((snapshot.backend == EControllerBackend::initialising) && calls.directory && !snapshot.count));
    const std::uint64_t busy = fixture.submit(ECommand::acquire_controller, SAcquireController{ { 2u }, 0u, 1u, 1u });
    fixture.step();
    TEST_EXPECT(ctx, (fixture.terminal(busy) == EServiceStatus::busy));
    calls.interrupted = 2u;
    calls.range_interrupts = 2u;
    calls.poll_interrupts = 2u;
    fixture.step();
    TEST_EXPECT(ctx, (calls.directory && calls.cursor && (calls.cursor < calls.count) &&
        SPlatformInputTestAccess::controllers(*fixture.runtime).work_pending));
    snapshot = evdev_scan(fixture, catalogue, false);
    TEST_EXPECT(ctx, ((snapshot.backend == EControllerBackend::ready) && (snapshot.count == k_device_capacity) &&
        snapshot.overflow && !snapshot.error && (calls.directories == 1u) && !calls.nodes[k_device_capacity].attempts));

    //  A partial pass or even a completed omission does not retire a live file.
    const std::uint64_t first = SPlatformInputTestAccess::device(*fixture.runtime, 1u);
    calls.nodes[0].omit = true;
    calls.interrupted = 1000u;
    fixture.clock.time += 500000000u;
    const unsigned reads = calls.reads;
    fixture.step();
    TEST_EXPECT(ctx, (calls.directory && ((calls.reads - reads) <= 64u) && calls.nodes[0].active));
    calls.interrupted = 0u;
    snapshot = evdev_scan(fixture, catalogue, false);
    TEST_EXPECT(ctx, (first && (SPlatformInputTestAccess::device(*fixture.runtime, 1u) == first) && calls.nodes[0].active));
    calls.nodes[0].absent = true;
    snapshot = evdev_scan(fixture, catalogue);
    TEST_EXPECT(ctx, ((snapshot.count == k_device_capacity) && snapshot.overflow && !calls.nodes[0].active &&
        calls.nodes[k_device_capacity].active && !SPlatformInputTestAccess::device(*fixture.runtime, 1u)));
}

static void evdev_replacement(TTestContext& ctx)
{
    tests::SEvdevCalls calls{ ctx };
    calls.count = 3u;
    SFixture fixture{ ctx, true, SNative::adapter(), calls.adapter };
    SCatalogue catalogue;
    TEST_EXPECT(ctx, catalogue.acquire(fixture));
    if (!catalogue.view) return;
    SCatalogueSnapshot snapshot = evdev_scan(fixture, catalogue, false);
    const std::uint64_t one = SPlatformInputTestAccess::device(*fixture.runtime, 1u);
    const std::uint64_t two = SPlatformInputTestAccess::device(*fixture.runtime, 2u);
    TEST_EXPECT(ctx, ((snapshot.count == 3u) && one && two && (one != two)));
    SUse first, second;
    if (!first.acquire(fixture, EConnection::controller) || !second.acquire(fixture, EConnection::controller, true))
    {
        return;
    }
    first.activate(fixture);
    second.activate(fixture);
    controller_settle(fixture, first);
    controller_settle(fixture, second);
    TEST_EXPECT(ctx, ((first.reader.snapshot().device == one) && (second.reader.snapshot().device == two)));
    const std::uint64_t generation = second.reader.snapshot().action_generation;

    calls.poll_interrupts = 1u;
    calls.nodes[0].events = POLLHUP | POLLIN;
    snapshot = evdev_scan(fixture, catalogue, false);
    const std::uint64_t replacement = SPlatformInputTestAccess::device(*fixture.runtime, 4u);
    TEST_EXPECT(ctx, ((snapshot.count == 3u) && replacement && (replacement != one) &&
        (calls.nodes[0].opens == 2u) && (calls.nodes[0].closes == 1u)));
    fixture.runtime->controller_departed(1u); //  A late removal cannot revoke its successor.
    controller_settle(fixture, first);
    second.drain(fixture);
    TEST_EXPECT(ctx, (!first.reader.snapshot().device && (first.reader.snapshot().controller_state == EControllerState::disconnected) &&
        (second.reader.snapshot().device == two) && (second.reader.snapshot().action_generation == generation)));
    const std::uint64_t stale = fixture.submit(ECommand::assign_device,
        SAssignDevice{ first.view->connection, one, first.reader.snapshot().action_generation });
    fixture.step();
    TEST_EXPECT(ctx, (fixture.terminal(stale) == EServiceStatus::stale));
    const std::uint64_t assign = fixture.submit(ECommand::assign_device,
        SAssignDevice{ first.view->connection, replacement, first.reader.snapshot().action_generation });
    fixture.step();
    TEST_EXPECT(ctx, (fixture.terminal(assign) == EServiceStatus::success));
    controller_settle(fixture, first);
    TEST_EXPECT(ctx, (first.reader.snapshot().device == replacement));

    fixture.runtime->input_focus(false);
    calls.nodes[2].events = POLLERR; //  Revoked, unclaimed and suppressed.
    calls.nodes[2].open_error = EPERM;
    snapshot = evdev_scan(fixture, catalogue, false);
    TEST_EXPECT(ctx, ((snapshot.count == 2u) && (snapshot.error == EPERM) && !calls.nodes[2].active));
    calls.nodes[2].open_error = 0;
    snapshot = evdev_scan(fixture, catalogue);
    TEST_EXPECT(ctx, ((snapshot.count == 3u) && !snapshot.error && !SPlatformInputTestAccess::device(*fixture.runtime, 3u) &&
        SPlatformInputTestAccess::device(*fixture.runtime, 5u)));
    fixture.runtime->input_focus(true);
    calls.next_error = EIO;
    snapshot = evdev_scan(fixture, catalogue);
    TEST_EXPECT(ctx, ((snapshot.backend == EControllerBackend::failed) && (snapshot.error == EIO) &&
        !snapshot.count && !SPlatformInputTestAccess::controllers(*fixture.runtime).state));
    controller_settle(fixture, first);
    controller_settle(fixture, second);
    TEST_EXPECT(ctx, ((first.reader.snapshot().controller_state == EControllerState::unavailable) &&
        (second.reader.snapshot().controller_state == EControllerState::unavailable)));
}

//==============================================================================
//  Linux gamepad reports through production discovery, mapping and the reader
//==============================================================================

static void evdev_layouts(TTestContext& ctx)
{
    tests::SEvdevCalls calls{ ctx };
    calls.count = 13u;
    calls.nodes[1].id.product = 0x02ea;
    calls.nodes[2].dualsense();
    calls.nodes[3].id.bustype = BUS_BLUETOOTH;
    calls.nodes[4].driver = "../../drivers/playstation";
    calls.nodes[5].id.product = 0x9999;
    calls.nodes[6].buttons &= ~(1ul << (BTN_SELECT & 63u));
    calls.nodes[7].axes &= ~(1ul << ABS_RZ);
    calls.nodes[8].absolute[ABS_RX].minimum = 0;
    calls.nodes[9].absolute[ABS_Z].maximum = 0;
    calls.nodes[10].axes &= ~(1ul << ABS_HAT0Y);
    calls.nodes[10].dpad = 7ul << 32u;
    calls.nodes[11].absolute[ABS_HAT0X].minimum = 0;
    calls.nodes[12].dualsense();
    calls.nodes[12].absolute[ABS_Y].maximum = 1;
    SFixture fixture{ ctx, true, SNative::adapter(), calls.adapter };
    SCatalogue catalogue;
    TEST_EXPECT(ctx, catalogue.acquire(fixture));
    if (!catalogue.view) return;
    const SCatalogueSnapshot snapshot = evdev_scan(fixture, catalogue, false);
    TEST_EXPECT(ctx, ((snapshot.backend == EControllerBackend::ready) && (snapshot.count == calls.count) && !snapshot.error));
    for (unsigned i = 0u; i < calls.count; ++i)
    {
        const platform::native::SControllerInfo* const info = SPlatformInputTestAccess::info(*fixture.runtime, (i + 1u));
        TEST_EXPECT(ctx, (info && (info->eligible == (i < 3u)) && (calls.nodes[i].samples == ((i < 3u) ? 1u : 0u))));
    }
    const std::uint64_t unsupported = SPlatformInputTestAccess::device(*fixture.runtime, 4u);
    const std::uint64_t request = fixture.submit(ECommand::acquire_controller, SAcquireController{ { 2u }, unsupported, 1u, 1u });
    fixture.step();
    TEST_EXPECT(ctx, (unsupported && (fixture.terminal(request) == EServiceStatus::unsupported)));
}

struct SEvdevRun
{
    explicit SEvdevRun(TTestContext& context) noexcept :
        ctx{ context }, calls{ ctx }, fixture{ ctx, false, SNative::adapter(), calls.adapter }
    {
        calls.count = 1u;
    }

    TTestContext& ctx;
    tests::SEvdevCalls calls;
    SFixture fixture;
    SCatalogue catalogue;
    SUse use;
    tests::SEvdevNode& pad{ calls.nodes[0] };
    std::uint64_t sequence{};
    SInstallationToken installation;

    bool prepare(const std::string& schema)
    {
        const CAssetId source = fixture.schema_source();
        fixture.source = schema;
        const std::uint64_t install = fixture.submit(ECommand::install_configuration, SInstallConfiguration{ source });
        for (unsigned step = 0u; !installation_token(fixture, install).value && (step < 20000u); ++step) fixture.step();
        installation = installation_token(fixture, install);
        TEST_EXPECT(ctx, installation.value);
        TEST_EXPECT(ctx, catalogue.acquire(fixture));
        return catalogue.view && installation.value;
    }
    bool connect()
    {
        const SCatalogueSnapshot snapshot = evdev_scan(fixture, catalogue, false);
        TEST_EXPECT(ctx, ((snapshot.count == calls.count) && !snapshot.error));
        if (!use.acquire(fixture, EConnection::controller, false, installation, 8u, 4u))
        {
            return false;
        }
        use.activate(fixture);
        controller_settle(fixture, use);
        use.drain(fixture);
        TEST_EXPECT(ctx, (use.reader.snapshot().device && !use.reader.snapshot().ingress_pending &&
            !use.reader.snapshot().pending && !use.records && (pad.samples >= 2u)));
        return use.reader.snapshot().device != 0u;
    }
    bool start()
    {
        return prepare(tests::controller_schema()) && connect();
    }
    void settle()
    {
        controller_settle(fixture, use);
        use.drain(fixture);
    }
    void focus_cycle()
    {
        fixture.runtime->input_focus(false);
        fixture.runtime->input_focus(true);
        settle();
    }
    void pause_sample()
    {
        //  Leave the first key sample unfinished. A command can run
        //  before or after the next native turn, so cap that turn too.
        const unsigned samples = pad.samples;
        pad.range_error = 0;
        calls.advance_on_query = &fixture.clock.time;
        fixture.step();
        TEST_EXPECT(ctx, ((pad.samples == (samples + 1u)) && fixture.progress.work_pending));
    }
    void expect_new_sample()
    {
        fixture.step();
        calls.advance_on_query = nullptr;
        //  Resuming an axis query from the previous owner would retire
        //  this device. A fresh attempt starts with the keys.
        pad.range_error = EACCES;
        pad.before_keys = [](tests::SEvdevNode& node)
        {
            node.before_keys = nullptr;
            node.range_error = EAGAIN;
        };
    }
    void stop()
    {
        fixture.stop_now();
        const platform::native::SControllers& source = SPlatformInputTestAccess::controllers(*fixture.runtime);
        TEST_EXPECT(ctx, (!source.state && !source.work_pending && !calls.directory));
        for (unsigned i = 0u; i < calls.count; ++i)
        {
            TEST_EXPECT(ctx, (!calls.nodes[i].active && (calls.nodes[i].opens == calls.nodes[i].closes)));
        }
        SCatalogueSnapshot snapshot;
        TEST_EXPECT(ctx, ((catalogue.view->state->read(snapshot) == EStateRead::success) && !snapshot.count &&
            (snapshot.backend == EControllerBackend::closing)));
    }
    void pump(const unsigned turns = 12u)
    {
        for (unsigned i = 0u; i < turns; ++i) fixture.step();
    }
    void empty()
    {
        SInputEvent event;
        TEST_EXPECT(ctx, (use.reader.next(event) == EInputRead::empty));
    }
    SInputEvent take(const std::uint32_t subject, const EActionKind kind, const std::uint64_t time)
    {
        SInputEvent event;
        TEST_EXPECT(ctx, (use.reader.next(event) == EInputRead::record));
        TEST_EXPECT(ctx, ((use.reader.validate(event) == EInputValidation::current) &&
            (event.action.subject == subject) && (event.action.kind == kind) && !event.action.flags &&
            (event.action.sequence > sequence) && (event.action.time_ns == time) && (event.stream == k_actions) &&
            (event.device == use.reader.snapshot().device) && (event.clock_domain == use.reader.snapshot().clock_domain) &&
            (event.clock_epoch == use.reader.snapshot().clock_epoch) && (event.generation == use.reader.snapshot().action_generation)));
        sequence = event.action.sequence;
        return event;
    }
    SInputEvent digital(const unsigned index, const bool active, const std::uint64_t time = 10000000000u)
    {
        const SInputEvent event = take((100u + index), EActionKind::digital, time);
        SDigitalAction payload;
        std::memcpy(&payload, event.action.payload, sizeof(payload));
        TEST_EXPECT(ctx, (payload.active == static_cast<unsigned>(active)));
        return event;
    }
    void analog(const unsigned index, const float x, const float y = 0.0f)
    {
        const SInputEvent event = take((100u + index), ((index < 16u) ? EActionKind::vector : EActionKind::scalar), 10000000000u);
        SVectorAction payload;
        std::memcpy(&payload, event.action.payload, sizeof(payload));
        TEST_EXPECT(ctx, ((std::abs(payload.x - x) < 0.00001f) && (std::abs(payload.y - y) < 0.00001f)));
    }
};

static void evdev_buttons(TTestContext& ctx, const bool sony)
{
    SEvdevRun run{ ctx };
    tests::SEvdevNode& pad = run.pad;
    if (sony) pad.dualsense();
    else pad.dpad = 15ul << 32u;
    if (!run.start()) return;

    const int codes[]{ BTN_SOUTH, BTN_EAST, (sony ? BTN_WEST : BTN_X), (sony ? BTN_NORTH : BTN_Y),
        BTN_TL, BTN_TR, BTN_THUMBL, BTN_THUMBR, BTN_DPAD_UP, BTN_DPAD_DOWN, BTN_DPAD_LEFT, BTN_DPAD_RIGHT,
        BTN_START, BTN_SELECT };
    for (unsigned i = 0u; i < 14u; ++i)
    {
        if (sony && (i >= 8u) && (i < 12u))
        {
            continue;
        }
        const unsigned reads = pad.event_reads;
        pad.event(EV_KEY, codes[i], 1);
        pad.report(10, 1234);
        pad.event(EV_KEY, codes[i], 0);
        pad.report(10, 1234);
        run.pump();
        const SInputEvent down = run.digital(i, true, 10001234000u);
        const SInputEvent up = run.digital(i, false, 10001234000u);
        TEST_EXPECT(ctx, ((up.action.sequence == (down.action.sequence + 1u)) && (pad.event_reads == (reads + 1u)) &&
            (run.use.reader.snapshot().receipt_awake_ns == run.fixture.clock.time)));
        run.empty();
    }
    pad.event(EV_KEY, BTN_SOUTH, 2);
    pad.event(EV_KEY, BTN_MODE, 1);
    pad.event(EV_KEY, BTN_TL2, 1);
    pad.event(EV_KEY, BTN_TR2, 1);
    pad.event(EV_ABS, ABS_HAT0X, (sony ? -1 : 1));
    pad.event(EV_ABS, ABS_HAT0Y, (sony ? -1 : 1));
    pad.event(EV_KEY, BTN_DPAD_LEFT, (sony ? 0 : 1));
    pad.event(EV_KEY, BTN_DPAD_UP, (sony ? 0 : 1));
    pad.report(10, 1234);
    pad.event(EV_ABS, ABS_HAT0X, 0);
    pad.event(EV_ABS, ABS_HAT0Y, 0);
    pad.event(EV_KEY, BTN_DPAD_LEFT, 0);
    pad.event(EV_KEY, BTN_DPAD_UP, 0);
    pad.report(10, 1234);
    if (sony)
    {
        pad.event(EV_ABS, ABS_HAT0X, 1);
        pad.event(EV_ABS, ABS_HAT0Y, 1);
    }
    else
    {
        pad.event(EV_KEY, BTN_DPAD_DOWN, 1);
        pad.event(EV_KEY, BTN_DPAD_RIGHT, 1);
    }
    pad.report(10, 1234);
    run.pump();
    run.digital(8u, true, 10001234000u);
    run.digital(10u, true, 10001234000u);
    run.digital(8u, false, 10001234000u);
    run.digital(10u, false, 10001234000u);
    run.digital(9u, true, 10001234000u);
    run.digital(11u, true, 10001234000u);
    run.empty();
}

static void evdev_axes(TTestContext& ctx, const bool sony)
{
    SEvdevRun run{ ctx };
    tests::SEvdevNode& pad = run.pad;
    if (sony) pad.dualsense();
    else pad.id.product = 0x02ea;
    pad.absolute[ABS_X].flat = 25000;
    if (!run.start()) return;
    const int low = sony ? 0 : -32768;
    const int high = sony ? 255 : 32767;
    const int centre = sony ? 128 : 0;
    const int trigger = sony ? 255 : 1023;

    //  Split one report across several reads, interruptions and empty turns.
    pad.read_limit = 2u;
    pad.read_interrupts = 1u;
    pad.event(EV_ABS, ABS_X, low);
    pad.event(EV_ABS, ABS_RX, high);
    pad.event(EV_ABS, ABS_Z, trigger);
    pad.event(EV_ABS, ABS_RZ, trigger);
    run.pump();
    run.empty();
    TEST_EXPECT(ctx, ((pad.event_reads == 2u) && !SPlatformInputTestAccess::controllers(*run.fixture.runtime).work_pending));
    pad.report();
    run.pump();
    run.analog(14u, -1.0f);
    run.analog(15u, 1.0f);
    run.analog(16u, 1.0f);
    run.analog(17u, 1.0f);
    run.empty();

    pad.read_limit = 32u;
    pad.event(EV_ABS, ABS_X, centre);
    pad.event(EV_ABS, ABS_RX, centre);
    pad.event(EV_ABS, ABS_Y, low);
    pad.event(EV_ABS, ABS_RY, high);
    pad.event(EV_ABS, ABS_Z, 0);
    pad.report();
    pad.event(EV_ABS, ABS_Y, centre);
    pad.event(EV_ABS, ABS_RY, centre);
    pad.event(EV_ABS, ABS_RZ, 0);
    pad.report();
    run.pump();
    run.analog(14u, 0.0f, 1.0f);
    run.analog(15u, 0.0f, -1.0f);
    run.analog(16u, 0.0f);
    run.analog(14u, 0.0f);
    run.analog(15u, 0.0f);
    run.analog(17u, 0.0f);
    run.empty();

    //  Half travel on the negative side is exact for both layouts.
    //  Only the portable mapper applies the radial 0.15 dead zone.
    pad.event(EV_ABS, ABS_X, (sony ? 64 : -16384));
    pad.event(EV_ABS, ABS_RX, INT32_MIN);
    pad.event(EV_ABS, ABS_Z, INT32_MAX);
    pad.report();
    run.pump();
    run.analog(14u, (-0.35f / 0.85f));
    run.analog(15u, -1.0f);
    run.analog(16u, 1.0f);
    run.empty();
}

static void evdev_clock(TTestContext& ctx)
{
    SEvdevRun run{ ctx };
    if (!run.start()) return;
    tests::SEvdevNode& pad = run.pad;
    pad.event(EV_KEY, BTN_A, 1);
    pad.report(10, 100);
    run.pump();
    const SInputEvent first = run.digital(0u, true, 10000100000u);
    pad.event(EV_KEY, BTN_A, 0);
    pad.report(10, 99); //  A report itself went backwards.
    pad.event(EV_KEY, BTN_B, 1);
    pad.report(10, 101); //  Buffered behind the discontinuity.
    controller_settle(run.fixture, run.use);
    run.empty();
    const SInputSnapshot& state = run.use.reader.snapshot();
    TEST_EXPECT(ctx, ((state.device == first.device) && (state.clock_domain == first.clock_domain) &&
        (state.clock_epoch == (first.clock_epoch + 1u)) && (state.action_reasons == static_cast<unsigned>(EReason::source_clock)) &&
        (run.use.reader.validate(first) == EInputValidation::stale) && !run.use.records && !state.ingress_pending));

    //  No new report is needed to detect rollback of the selected clock.
    const std::uint64_t epoch = state.clock_epoch;
    run.calls.now = { 3, 0 };
    controller_settle(run.fixture, run.use);
    run.empty();
    TEST_EXPECT(ctx, ((state.device == first.device) && (state.clock_epoch == (epoch + 1u)) && !state.ingress_pending));
    pad.event(EV_KEY, BTN_A, 1);
    pad.report(3);
    run.pump();
    const SInputEvent after = run.digital(0u, true, 3000000000u);
    TEST_EXPECT(ctx, ((after.clock_epoch == state.clock_epoch) && (after.action.time_ns < first.action.time_ns)));

    const auto malformed = [&](const std::int64_t seconds, const std::int64_t micros)
    {
        const std::uint64_t losses = state.ingress_loss;
        pad.event(EV_KEY, BTN_A, 0);
        pad.report(seconds, micros);
        controller_settle(run.fixture, run.use);
        run.empty();
        TEST_EXPECT(ctx, ((state.ingress_loss == (losses + 1u)) && (state.device == first.device) &&
            (state.clock_epoch == after.clock_epoch) && !state.ingress_pending && !run.use.records));
    };
    malformed(-1, 0);
    malformed(3, -1);
    malformed(3, 1000000);
    malformed(18446744073, 709552); //  Seconds fit, adding microseconds overflows.
    malformed(INT64_MAX, 0);

    run.calls.now = { 18446744073, 709551615 };
    pad.event(EV_KEY, BTN_A, 1);
    pad.report(18446744073, 709551);
    run.pump();
    run.digital(0u, true, (UINT64_MAX - 615u));
    run.empty();
}

static void evdev_ordinal(TTestContext& ctx)
{
    //  Exercise the otherwise unreachable ordinal limit at the decoder.
    //  Dispatch handles the same reset request as a backwards report.
    using namespace platform::native;
    tests::SEvdevCalls calls{ ctx };
    SEvdevApi api{};
    api.time = &tests::SEvdevCalls::time;
    SEvdevClock clock;
    SEvdevDevice device;
    device.reports.ordinal = UINT64_MAX;
    device.reports.events[0].type = EV_SYN;
    device.reports.events[0].code = SYN_REPORT;
    device.reports.events[0].input_event_sec = 10;
    device.reports.count = 1u;
    SControllerReading reading;
    platform::native::SControllers source;
    TEST_EXPECT(ctx, (read_evdev(api, clock, device, false, reading, source) == EControllerRead::empty));
    TEST_EXPECT(ctx, (source.work_pending && device.reports.reset && (device.reports.ordinal == UINT64_MAX) && !reading.ordinal));
}

static void evdev_overrun(TTestContext& ctx)
{
    SEvdevRun run{ ctx };
    if (!run.start()) return;
    const SInputSnapshot& state = run.use.reader.snapshot();
    const std::uint64_t token = state.device;
    const std::uint64_t generation = state.action_generation;
    tests::SEvdevNode& pad = run.pad;
    pad.event(EV_KEY, BTN_A, 1);
    pad.event(EV_SYN, SYN_DROPPED, 0);
    pad.event(EV_KEY, BTN_B, 1);
    pad.report();
    pad.event(EV_KEY, BTN_B, 0);
    pad.report();
    controller_settle(run.fixture, run.use);
    run.empty();
    TEST_EXPECT(ctx, ((state.device == token) && (state.ingress_loss == 1u) &&
        (state.action_generation == (generation + 1u)) && !state.ingress_pending &&
        (state.action_reasons == static_cast<unsigned>(EReason::native_history)) && !run.use.records));
    pad.event(EV_KEY, BTN_A, 0);
    pad.report();
    pad.event(EV_KEY, BTN_A, 1);
    pad.report();
    run.pump();
    run.digital(0u, true);
    run.empty();
}

static void evdev_pending_replacement(TTestContext& ctx)
{
    SEvdevRun run{ ctx };
    if (!run.start()) return;
    const std::uint64_t old = run.use.reader.snapshot().device;
    tests::SEvdevNode& pad = run.pad;
    pad.event(EV_KEY, BTN_A, 1);
    run.pump();
    run.empty();
    TEST_EXPECT(ctx, (pad.event_reads == 1u));
    pad.report(); //  The old file has a readable tail and a hangup.
    pad.events = POLLIN | POLLHUP;
    pad.held = {};
    controller_settle(run.fixture, run.use);
    run.empty();
    const SInputSnapshot& state = run.use.reader.snapshot();
    const std::uint64_t replacement = SPlatformInputTestAccess::device(*run.fixture.runtime, 2u);
    TEST_EXPECT(ctx, (!state.device && !run.use.records && (pad.event_reads == 1u) && replacement && (replacement != old)));
    const std::uint64_t request = run.fixture.submit(ECommand::assign_device,
        SAssignDevice{ run.use.view->connection, replacement, state.action_generation });
    run.fixture.step();
    TEST_EXPECT(ctx, (run.fixture.terminal(request) == EServiceStatus::success));
    controller_settle(run.fixture, run.use);
    run.empty();
    pad.event(EV_KEY, BTN_B, 1);
    pad.report();
    run.pump();
    const SInputEvent event = run.digital(1u, true);
    TEST_EXPECT(ctx, ((event.device == replacement) && !run.use.records));
    run.empty();
}

//==============================================================================
//  Evdev cutover, identity and recovery
//==============================================================================

static void evdev_first_press(TTestContext& ctx, const bool held_before_open)
{
    SEvdevRun run{ ctx };
    //  The physical histories differ, but the driver supplies identical
    //  neutral snapshots and the same first report in both cases.
    bool physical = held_before_open;
    if (!run.start()) return;
    if (!physical) physical = true;
    run.pad.event(EV_KEY, BTN_A, physical);
    run.pad.report();
    run.pump();
    run.digital(0u, true);
    run.empty();
    run.pad.event(EV_KEY, BTN_A, 0);
    run.pad.report();
    run.pump();
    run.digital(0u, false);
    run.calls.now = { 7200, 0 };
    run.pump();
    run.empty();
    TEST_EXPECT(ctx, (!run.use.reader.snapshot().ingress_loss && !run.fixture.progress.work_pending));
    run.pad.event(EV_KEY, BTN_A, 1);
    run.pad.report(7200);
    run.pump();
    run.digital(0u, true, 7200000000000u);
    run.empty();
}

static void evdev_known_holds(TTestContext& ctx)
{
    SEvdevRun run{ ctx };
    tests::SEvdevNode& pad = run.pad;
    pad.held.set(BTN_A, true);
    pad.absolute[ABS_X].value = 32767;
    pad.absolute[ABS_Z].value = 1023;
    run.calls.range_interrupts = 100000u;
    if (!run.prepare(tests::controller_schema())) return;
    TEST_EXPECT(ctx, (run.calls.directory && pad.active && !pad.samples));
    run.fixture.runtime->input_focus(false);
    run.fixture.runtime->input_focus(true);
    run.calls.range_interrupts = 0u;
    pad.event(EV_KEY, BTN_B, 1);
    pad.report();
    pad.event(EV_KEY, BTN_B, 0);
    pad.report();
    if (!run.connect()) return;
    TEST_EXPECT(ctx, (pad.events_in.empty() && !run.use.records));
    pad.event(EV_ABS, ABS_X, 16000);
    pad.event(EV_ABS, ABS_Z, 640);
    pad.report();
    run.pump();
    run.empty();

    //  Re-arm one control while the other two remain held.
    pad.event(EV_KEY, BTN_A, 0);
    pad.report();
    pad.event(EV_KEY, BTN_A, 1);
    pad.report();
    run.pump();
    run.digital(0u, true);
    run.empty();
    pad.event(EV_ABS, ABS_Z, 0);
    pad.report();
    pad.event(EV_ABS, ABS_Z, 1023);
    pad.report();
    run.pump();
    run.analog(16u, 1.0f);
    run.empty();

    //  A loss and return entirely between dispatch turns still needs a
    //  fresh baseline. Movement of the held stick cannot reactivate A.
    const unsigned samples = pad.samples;
    run.focus_cycle();
    TEST_EXPECT(ctx, ((pad.samples > samples) && !run.use.records));
    pad.event(EV_ABS, ABS_X, 0);
    pad.report();
    pad.event(EV_ABS, ABS_X, -32768);
    pad.report();
    run.pump();
    run.analog(14u, -1.0f);
    run.empty();
    run.fixture.runtime->input_focus(false);
    pad.event(EV_KEY, BTN_B, 1);
    pad.report();
    pad.event(EV_KEY, BTN_B, 0);
    pad.report();
    const unsigned reads = pad.reads;
    run.pump();
    TEST_EXPECT(ctx, ((pad.reads == reads) && !run.fixture.progress.work_pending));
    run.fixture.runtime->input_focus(true);
    run.settle();
    TEST_EXPECT(ctx, (!run.use.records && pad.events_in.empty()));
    pad.event(EV_KEY, BTN_B, 1);
    pad.report();
    run.pump();
    run.digital(1u, true);
    run.empty();
}

static void evdev_query_races(TTestContext& ctx)
{
    SEvdevRun run{ ctx };
    if (!run.start()) return;
    tests::SEvdevNode& pad = run.pad;
    pad.flush_keys = true;
    pad.before_keys = [](tests::SEvdevNode& node)
    {
        node.before_keys = nullptr;
        node.event(EV_KEY, BTN_A, 1);
        node.report();
    };
    pad.after_axis = [](tests::SEvdevNode& node, const unsigned axis)
    {
        if (axis != ABS_X) return;
        node.after_axis = nullptr;
        node.event(EV_ABS, ABS_X, 32767);
        node.report();
    };
    run.focus_cycle();
    TEST_EXPECT(ctx, ((pad.flushed == 1u) && !run.use.records && pad.events_in.empty() &&
        !run.use.reader.snapshot().ingress_pending));
    pad.event(EV_KEY, BTN_A, 0);
    pad.event(EV_ABS, ABS_X, 16000);
    pad.report();
    pad.event(EV_KEY, BTN_A, 1);
    pad.report();
    run.pump();
    run.digital(0u, true);
    run.empty();

    //  A complete packet arrives after the final axis query. Its held B
    //  is part of the baseline. The first fresh X remains an ordinary edge.
    pad.after_axis = [](tests::SEvdevNode& node, const unsigned axis)
    {
        if ((axis == ABS_HAT0Y) && (node.samples & 1u))
        {
            node.after_axis = nullptr;
            node.event(EV_KEY, BTN_B, 1);
            node.report();
        }
    };
    run.focus_cycle();
    TEST_EXPECT(ctx, (!pad.after_axis && !run.use.records && pad.events_in.empty()));
    pad.event(EV_KEY, BTN_X, 1);
    pad.report();
    run.pump();
    run.digital(2u, true);
    run.empty();

    //  A key arrives between the two queries. The second query flushes
    //  that edge, so there is no event to reconcile the disagreement.
    const unsigned samples = pad.samples;
    pad.after_axis = [](tests::SEvdevNode& node, const unsigned axis)
    {
        if (axis != ABS_HAT0Y) return;
        node.after_axis = nullptr;
        node.event(EV_KEY, BTN_Y, 1);
        node.report();
    };
    run.focus_cycle();
    TEST_EXPECT(ctx, ((pad.flushed == 2u) && (pad.samples == (samples + 4u)) && !run.use.records &&
        pad.events_in.empty() && !run.use.reader.snapshot().ingress_pending));
    pad.event(EV_KEY, BTN_Y, 0);
    pad.report();
    pad.event(EV_KEY, BTN_Y, 1);
    pad.report();
    run.pump();
    run.digital(3u, true);
    run.empty();
}

static void evdev_release_pulse(TTestContext& ctx)
{
    SEvdevRun run{ ctx };
    std::string schema = tests::controller_schema();
    const std::string digital = R"("id":100,"kind":"digital_state")";
    const std::string binding = R"("action":100,"source":100,"parameters":0,"activation":"regular")";
    schema.replace(schema.find(digital), digital.size(), R"("id":100,"kind":"pulse")");
    for (std::size_t pos = schema.find(binding); pos != std::string::npos; pos = schema.find(binding))
    {
        schema.replace(pos, binding.size(), R"("action":100,"source":100,"parameters":0,"activation":"release_press")");
    }
    if (!run.prepare(schema) || !run.connect())
    {
        return;
    }
    tests::SEvdevNode& pad = run.pad;
    pad.event(EV_KEY, BTN_A, 1);
    pad.report();
    run.pump();
    run.empty();
    pad.event(EV_SYN, SYN_DROPPED, 0);
    pad.event(EV_KEY, BTN_A, 0);
    pad.report();
    run.settle();
    TEST_EXPECT(ctx, (!run.use.records && (run.use.reader.snapshot().ingress_loss == 1u)));
    pad.event(EV_KEY, BTN_A, 1);
    pad.report();
    run.pump();
    run.empty();
    run.focus_cycle();
    pad.event(EV_KEY, BTN_A, 0);
    pad.report();
    run.pump();
    run.empty();
    pad.event(EV_KEY, BTN_A, 1);
    pad.report();
    pad.event(EV_KEY, BTN_A, 0);
    pad.report();
    run.pump();
    const SInputEvent pulse = run.take(100u, EActionKind::pulse, 10000000000u);
    run.empty();
    //  The same release binding must not fire when a held pad disappears.
    pad.event(EV_KEY, BTN_A, 1);
    pad.report();
    run.pump();
    run.empty();
    pad.absent = true;
    pad.events = POLLHUP;
    run.settle();
    const SInputSnapshot& state = run.use.reader.snapshot();
    TEST_EXPECT(ctx, (!run.use.records && (state.controller_state == EControllerState::disconnected) &&
        (state.committed == (pulse.action.sequence + 1u))));
    run.empty();
}

static void evdev_age(TTestContext& ctx)
{
    SEvdevRun run{ ctx };
    if (!run.start()) return;
    const SInputSnapshot& state = run.use.reader.snapshot();
    const std::uint64_t token = state.device;
    run.calls.now = { 10, 100000000 };
    run.pad.event(EV_KEY, BTN_A, 1);
    run.pad.report();
    run.pad.event(EV_KEY, BTN_A, 0);
    run.pad.report();
    run.pump(1u);
    run.digital(0u, true);
    TEST_EXPECT(ctx, (!state.ingress_loss && (run.pad.event_reads == 1u)));
    ++run.calls.now.tv_nsec; //  The second unread report is now 100 ms + 1 ns old.
    run.settle();
    TEST_EXPECT(ctx, ((state.ingress_loss == 1u) && (state.device == token) && !run.use.records && !state.ingress_pending));
    run.pad.event(EV_KEY, BTN_A, 1);
    run.pad.report(10, 100000);
    run.pump();
    run.digital(0u, true, 10100000000u);
    run.empty();
}

static void evdev_stalled(TTestContext& ctx)
{
    SEvdevRun run{ ctx };
    if (!run.start()) return;
    const SInputSnapshot& state = run.use.reader.snapshot();
    const std::uint64_t token = state.device;
    tests::SEvdevNode& pad = run.pad;
    //  A broken sample does not release A, even if later queries disagree
    //  about A with no corresponding report.
    pad.event(EV_KEY, BTN_A, 1);
    pad.report();
    run.pump();
    run.digital(0u, true);
    pad.key_bytes = 1;
    pad.event(EV_SYN, SYN_DROPPED, 0);
    pad.report();
    run.pump();
    const unsigned reads = pad.reads;
    run.calls.now.tv_nsec += 200000000;
    run.pump();
    TEST_EXPECT(ctx, ((pad.reads == reads) && !run.fixture.progress.work_pending));
    run.settle();
    TEST_EXPECT(ctx, (state.ingress_pending && !state.pending && (state.ingress_loss == 1u) && !run.fixture.progress.work_pending));
    const std::uint64_t generation = state.action_generation;
    pad.key_bytes = KEY_CNT >> 3u;
    pad.range_error = EIO;
    run.pump();
    run.empty();
    TEST_EXPECT(ctx, (state.ingress_pending && (state.ingress_loss == 1u) && (state.device == token)));
    pad.range_error = 0;
    pad.absolute[ABS_X].value = INT32_MAX;
    run.pump();
    run.empty();
    TEST_EXPECT(ctx, (state.ingress_pending && (state.ingress_loss == 1u) && !run.fixture.progress.work_pending));
    pad.absolute[ABS_X].value = 0;
    //  Both queries return valid values, but the concurrent report
    //  contains an out-of-range trigger that would clamp to neutral.
    pad.after_axis = [](tests::SEvdevNode& node, const unsigned axis)
    {
        if (axis != ABS_HAT0Y) return;
        node.event(EV_ABS, ABS_Z, -1);
        node.report(10, 250000);
        node.absolute[ABS_Z].value = 0;
    };
    run.pump();
    run.empty();
    TEST_EXPECT(ctx, (state.ingress_pending && (state.ingress_loss == 1u) && !run.fixture.progress.work_pending));
    pad.after_axis = nullptr;
    pad.before_keys = [](tests::SEvdevNode& node) { node.held.set(BTN_A, !node.held.has(BTN_A)); };
    run.calls.now.tv_nsec += 100000001;
    run.pump();
    run.empty();
    TEST_EXPECT(ctx, (state.ingress_pending && !state.pending && (state.ingress_loss == 2u) &&
        (state.action_generation == generation) && (state.device == token) && !run.fixture.progress.work_pending));
    run.calls.now.tv_nsec += 200000000;
    run.pump();
    run.empty();
    TEST_EXPECT(ctx, ((state.ingress_loss == 2u) && !run.fixture.progress.work_pending && !pad.closes));
    pad.before_keys = nullptr;
    run.pump();
    run.empty();
    TEST_EXPECT(ctx, (!state.ingress_pending && (state.device == token) && !run.use.records && !pad.closes));
    pad.event(EV_KEY, BTN_A, 0);
    pad.report(10, 550000);
    pad.event(EV_KEY, BTN_A, 1);
    pad.report(10, 550000);
    run.pump();
    run.digital(0u, true, 10550000000u);
    run.empty();

    //  Losing permission on the verified file does retire the claim.
    pad.range_error = EACCES;
    pad.open_error = EACCES;
    run.focus_cycle();
    run.settle();
    TEST_EXPECT(ctx, (!state.device && (pad.closes == 1u) && !pad.active && !run.use.records));
}

static void evdev_motion(TTestContext& ctx)
{
    SEvdevRun run{ ctx };
    if (!run.start()) return;
    tests::SEvdevNode& pad = run.pad;
    const SInputSnapshot& state = run.use.reader.snapshot();
    const std::uint64_t token = state.device;
    //  Motion during each sample, and another report on each Host turn.
    //  Both copies converge once the concurrent packets are folded.
    pad.after_axis = [](tests::SEvdevNode& node, const unsigned axis)
    {
        if (axis != ABS_X) return;
        node.event(EV_ABS, ABS_X, ((node.samples & 1u) ? 18000 : 25000));
        node.report();
    };
    run.fixture.runtime->input_focus(false);
    run.fixture.runtime->input_focus(true);
    run.pump();
    run.use.drain(run.fixture);
    run.use.acknowledge(run.fixture);
    for (int i = 0; i < 16; ++i)
    {
        pad.event(EV_ABS, ABS_X, (20000 + i));
        pad.report();
        run.fixture.step();
    }
    run.empty();
    TEST_EXPECT(ctx, (!state.ingress_pending && !state.ingress_loss && !run.use.records));
    pad.after_axis = nullptr;
    //  An adversarial source can fill every read without ever draining.
    //  Bound each attempt, expose the stall and stop requesting extra turns.
    pad.before_read = [](tests::SEvdevNode& node)
    {
        node.event(EV_ABS, ABS_X, ((node.reads & 1u) ? 10000 : 20000));
        node.report();
    };
    run.focus_cycle();
    TEST_EXPECT(ctx, (state.ingress_pending && !state.pending && !state.ingress_loss && !run.fixture.progress.work_pending));
    run.calls.now.tv_nsec += 100000001;
    run.pump();
    run.empty();
    TEST_EXPECT(ctx, ((state.ingress_loss == 1u) && state.ingress_pending && (state.device == token) &&
        !run.fixture.progress.work_pending && !pad.closes));
    const unsigned reads = pad.reads;
    run.pump(8u);
    run.empty();
    TEST_EXPECT(ctx, (((pad.reads - reads) <= 16u) && (state.ingress_loss == 1u) && !run.fixture.progress.work_pending));
    pad.before_read = nullptr;
    run.pump();
    run.empty();
    TEST_EXPECT(ctx, (!state.ingress_pending && (state.device == token) && !run.use.records));
    pad.event(EV_KEY, BTN_A, 1);
    pad.report(10, 150000);
    run.pump();
    run.digital(0u, true, 10150000000u);
    run.empty();
}

static void evdev_second_drop(TTestContext& ctx)
{
    SEvdevRun run{ ctx };
    if (!run.start()) return;
    const SInputSnapshot& state = run.use.reader.snapshot();
    const std::uint64_t token = state.device;
    tests::SEvdevNode& pad = run.pad;
    pad.event(EV_SYN, SYN_DROPPED, 0);
    pad.event(EV_KEY, BTN_A, 1);
    pad.report();
    pad.range_error = EAGAIN;
    run.settle();
    TEST_EXPECT(ctx, ((state.ingress_loss == 1u) && state.ingress_pending && !state.pending));
    const std::uint64_t generation = state.action_generation;
    run.pause_sample();
    run.calls.advance_on_query = nullptr;
    pad.after_axis = [](tests::SEvdevNode& node, const unsigned axis)
    {
        if (axis != ABS_HAT0Y) return;
        node.event(EV_KEY, BTN_B, 1);
        node.event(EV_SYN, SYN_DROPPED, 0);
        node.event(EV_KEY, BTN_B, 0);
        node.report();
    };
    run.pump();
    run.empty();
    TEST_EXPECT(ctx, ((state.ingress_loss == 2u) && state.ingress_pending && !state.pending &&
        (state.action_generation == generation) && !run.fixture.progress.work_pending));
    pad.after_axis = nullptr;
    run.pump();
    run.empty();
    TEST_EXPECT(ctx, ((state.ingress_loss == 2u) && !state.ingress_pending && (state.device == token)));
    pad.event(EV_KEY, BTN_A, 0);
    pad.event(EV_KEY, BTN_B, 1);
    pad.report();
    run.pump();
    run.digital(1u, true);
    run.empty();
}

static void evdev_supersession(TTestContext& ctx)
{
    SEvdevRun run{ ctx };
    if (!run.start()) return;
    const SInputSnapshot& state = run.use.reader.snapshot();
    const std::uint64_t token = state.device;
    tests::SEvdevNode& pad = run.pad;
    pad.range_error = EAGAIN;
    run.focus_cycle();
    TEST_EXPECT(ctx, (state.ingress_pending && !state.pending));
    const auto verify = [&]()
    {
        run.expect_new_sample();
        run.settle();
        //  More than 100 ms since the earlier attempt, but less than
        //  100 ms since this one. The superseded timer must not fire.
        run.calls.now.tv_nsec += 60000000;
        run.pump();
        run.empty();
        TEST_EXPECT(ctx, (state.ingress_pending && !state.pending && !state.ingress_loss &&
            (state.device == token) && !pad.before_keys && !run.fixture.progress.work_pending));
    };
    run.calls.now.tv_nsec += 60000000;
    run.pause_sample();
    const std::uint64_t context = run.fixture.submit(ECommand::select_context, SSelectContext{ run.use.view->connection, 5u });
    verify();
    TEST_EXPECT(ctx, ((run.fixture.terminal(context) == EServiceStatus::success) && (state.context == 5u)));
    run.pause_sample();
    const std::uint64_t request = run.fixture.submit(ECommand::assign_device,
        SAssignDevice{ run.use.view->connection, token, state.action_generation });
    verify();
    TEST_EXPECT(ctx, (run.fixture.terminal(request) == EServiceStatus::success));
    run.pause_sample();
    run.fixture.runtime->input_focus(false);
    run.fixture.runtime->input_focus(true);
    verify();
    run.pause_sample();
    TEST_EXPECT(ctx, run.fixture.restrictions.begin_invocation(run.fixture.provider.instance, true));
    run.fixture.runtime->enter_modal(false);
    run.fixture.runtime->enter_modal(true);
    run.fixture.runtime->leave_modal(false);
    run.fixture.runtime->leave_modal(true);
    TEST_EXPECT(ctx, run.fixture.restrictions.end_invocation());
    verify();
    const std::uint64_t epoch = state.clock_epoch;
    run.pause_sample();
    run.calls.now = { 9, 0 };
    verify();
    TEST_EXPECT(ctx, (state.clock_epoch == (epoch + 1u)));

    pad.range_error = 0;
    run.pump();
    run.empty();
    TEST_EXPECT(ctx, (!state.ingress_pending && (state.device == token) && !pad.closes));
    pad.event(EV_KEY, BTN_A, 1);
    pad.report(9, 60000);
    run.pump();
    run.digital(0u, true, 9060000000u);
    run.empty();
}

static void evdev_split_packets(TTestContext& ctx)
{
    SEvdevRun run{ ctx };
    if (!run.start()) return;
    tests::SEvdevNode& pad = run.pad;
    pad.read_limit = 1u;
    pad.event(EV_KEY, BTN_A, 1);
    pad.report();
    const unsigned reads = pad.reads;
    run.fixture.step();
    run.empty();
    TEST_EXPECT(ctx, (((pad.reads - reads) == 2u) && pad.events_in.empty() && run.fixture.progress.work_pending));
    run.fixture.step();
    run.digital(0u, true);
    run.empty();
    run.fixture.step();
    TEST_EXPECT(ctx, !run.fixture.progress.work_pending);

    //  With no tail there is nothing to schedule. Resume the working
    //  packet on the next real input, retaining the first change.
    pad.event(EV_KEY, BTN_A, 0);
    run.pump();
    run.empty();
    TEST_EXPECT(ctx, !run.fixture.progress.work_pending);
    pad.report();
    run.pump();
    run.digital(0u, false);
    run.empty();

    //  Invalidate both a staged press and a prefetched report. A second
    //  partial in the kernel must reach a boundary before any new sample.
    pad.event(EV_KEY, BTN_A, 1);
    pad.report();
    run.fixture.step();
    run.empty();
    TEST_EXPECT(ctx, (pad.events_in.empty() && run.fixture.progress.work_pending));
    pad.event(EV_KEY, BTN_A, 0);
    const unsigned samples = pad.samples;
    run.focus_cycle();
    const SInputSnapshot& state = run.use.reader.snapshot();
    TEST_EXPECT(ctx, (state.ingress_pending && !state.pending && !run.use.records &&
        (pad.samples == samples) && !run.fixture.progress.work_pending));
    pad.report();
    run.pump();
    run.empty();
    TEST_EXPECT(ctx, (!state.ingress_pending && (pad.samples > samples)));
    pad.event(EV_KEY, BTN_B, 1);
    pad.report();
    run.pump();
    run.digital(1u, true);
    run.empty();

    //  An unconsumed tail from before a context change cannot be
    //  interpreted as ordinary input in the new context.
    pad.event(EV_KEY, BTN_A, 1);
    run.fixture.step();
    run.empty();
    const std::uint64_t request = run.fixture.submit(ECommand::select_context, SSelectContext{ run.use.view->connection, 5u });
    run.settle();
    TEST_EXPECT(ctx, ((run.fixture.terminal(request) == EServiceStatus::success) && state.ingress_pending &&
        (state.context == 5u) && !run.use.records && !run.fixture.progress.work_pending));
    pad.report();
    run.pump();
    run.empty();
    pad.event(EV_KEY, BTN_A, 0);
    pad.report();
    pad.event(EV_KEY, BTN_A, 1);
    pad.report();
    run.pump();
    run.digital(0u, true);
    run.empty();
}

static void evdev_pipe_transfer(TTestContext& ctx)
{
    SEvdevRun run{ ctx };
    if (!run.prepare(tests::controller_schema())) return;
    (void)evdev_scan(run.fixture, run.catalogue, false);
    run.pad.range_error = EAGAIN;
    if (!run.use.acquire(run.fixture, EConnection::controller, false, run.installation, 8u, 4u))
    {
        return;
    }
    run.use.activate(run.fixture);
    run.settle();
    const SInputSnapshot previous = run.use.reader.snapshot();
    TEST_EXPECT(ctx, (previous.ingress_pending && !previous.pending && !previous.ingress_loss && previous.device));
    run.calls.now.tv_nsec += 60000000;
    run.pause_sample();
    const std::uint64_t release = run.fixture.submit(ECommand::assign_device,
        SAssignDevice{ run.use.view->connection, k_unassigned_device, previous.action_generation });
    run.expect_new_sample();
    run.settle();
    TEST_EXPECT(ctx, ((run.fixture.terminal(release) == EServiceStatus::success) && !run.use.reader.snapshot().device));
    SUse other;
    if (!other.acquire(run.fixture, EConnection::controller, true, run.installation, 8u, 4u, previous.device))
    {
        return;
    }
    other.activate(run.fixture);
    controller_settle(run.fixture, other);
    run.calls.now.tv_nsec += 60000000;
    run.pump();
    other.drain(run.fixture);
    const SInputSnapshot& state = other.reader.snapshot();
    TEST_EXPECT(ctx, ((state.action_generation == previous.action_generation) &&
        (other.view->connection.value != run.use.view->connection.value) && state.ingress_pending && !state.ingress_loss &&
        !run.pad.before_keys));
    run.pad.range_error = 0;
    run.pump();
    other.drain(run.fixture);
    TEST_EXPECT(ctx, (!state.ingress_pending && (state.device == previous.device) && !other.records && !run.pad.closes));
    run.pad.event(EV_KEY, BTN_A, 1);
    run.pad.report(10, 170000);
    run.pump();
    other.drain(run.fixture);
    TEST_EXPECT(ctx, ((other.records == 1u) && !run.use.records));
}

static void evdev_read_slice(TTestContext& ctx)
{
    SEvdevRun run{ ctx };
    if (!run.start()) return;
    SFixture& fixture = run.fixture;
    tests::SEvdevNode& pad = run.pad;
    const SInputSnapshot& state = run.use.reader.snapshot();
    const auto one_call = [&]()
    {
        const std::uint64_t before = fixture.clock.time;
        fixture.step();
        TEST_EXPECT(ctx, ((fixture.clock.time - before) == 500000u));
    };

    //  The first read consumes the full slice. Leave the tail in the
    //  kernel and retain the staged change through the ordinary yield.
    pad.read_limit = 1u;
    run.calls.advance_on_read = &fixture.clock.time;
    pad.event(EV_KEY, BTN_A, 1);
    pad.report();
    one_call();
    run.empty();
    TEST_EXPECT(ctx, ((pad.events_in.size() == 1u) && fixture.progress.work_pending));
    one_call();
    run.digital(0u, true);
    run.empty();
    one_call();
    TEST_EXPECT(ctx, !fixture.progress.work_pending);
    run.calls.advance_on_read = nullptr;
    pad.read_limit = 32u;

    //  Start recovery behind an acknowledged marker. Spend exactly one
    //  grant per read or ioctl, even for EAGAIN and the final drain.
    pad.range_error = EAGAIN;
    run.focus_cycle();
    pad.range_error = 0;
    const unsigned samples = pad.samples;
    const unsigned ranges = pad.ranges;
    const unsigned reads = pad.reads;
    pad.event(EV_KEY, BTN_A, 0);
    pad.report();
    run.calls.advance_on_read = run.calls.advance_on_query = &fixture.clock.time;
    one_call();
    TEST_EXPECT(ctx, ((pad.reads == (reads + 1u)) && (pad.samples == samples) && pad.events_in.empty()));
    one_call();
    TEST_EXPECT(ctx, ((pad.reads == (reads + 2u)) && (pad.samples == samples) && fixture.progress.work_pending));
    for (unsigned i = 0u; i < 18u; ++i)
    {
        //  A complete packet arrives between two separately budgeted
        //  snapshots. It must be incorporated without replay.
        if (i == 9u)
        {
            pad.event(EV_KEY, BTN_B, 1);
            pad.report();
        }
        one_call();
        run.empty();
        TEST_EXPECT(ctx, (state.ingress_pending && !state.ingress_loss && fixture.progress.work_pending));
    }
    TEST_EXPECT(ctx, ((pad.samples == (samples + 2u)) && (pad.ranges == (ranges + 16u)) && (pad.reads == (reads + 2u))));
    one_call();
    run.empty();
    TEST_EXPECT(ctx, (pad.events_in.empty() && state.ingress_pending && fixture.progress.work_pending));
    one_call();
    run.calls.advance_on_read = run.calls.advance_on_query = nullptr;
    run.pump();
    run.empty();
    TEST_EXPECT(ctx, (!state.ingress_pending && !state.ingress_loss && !fixture.progress.work_pending));
    pad.event(EV_KEY, BTN_B, 0);
    pad.event(EV_KEY, BTN_A, 1);
    pad.report();
    run.pump();
    run.digital(0u, true);
    run.empty();

    //  Interrupt a candidate in the middle of its first sample. No
    //  remaining query or buffered change can survive the focus fence.
    pad.range_error = EAGAIN;
    run.focus_cycle();
    pad.range_error = 0;
    run.calls.advance_on_query = &fixture.clock.time;
    one_call();
    run.calls.advance_on_query = nullptr;
    const unsigned interrupted = pad.samples;
    pad.event(EV_KEY, BTN_A, 0);
    pad.report();
    run.focus_cycle();
    TEST_EXPECT(ctx, ((pad.samples == (interrupted + 2u)) && !state.ingress_pending && !state.ingress_loss && !run.use.records));
    pad.event(EV_KEY, BTN_A, 1);
    pad.report();
    run.pump();
    run.digital(0u, true);
    run.empty();
}

static void evdev_held_hotplug(TTestContext& ctx)
{
    SEvdevRun run{ ctx };
    run.calls.count = 2u;
    if (!run.start()) return;
    SFixture& fixture = run.fixture;
    SUse other;
    if (!other.acquire(fixture, EConnection::controller, false, run.installation, 8u, 4u))
    {
        return;
    }
    other.activate(fixture);
    controller_settle(fixture, other);
    other.drain(fixture);
    const SInputSnapshot& survivor = run.use.reader.snapshot();
    const SInputSnapshot& peer = other.reader.snapshot();
    const std::uint64_t device = survivor.device;
    const std::uint64_t generation = survivor.action_generation;
    const std::uint64_t removed = peer.device;
    TEST_EXPECT(ctx, (removed && (device != removed) && !peer.ingress_pending && !other.records));

    tests::SEvdevNode& pad = run.pad;
    tests::SEvdevNode& replace = run.calls.nodes[1];
    pad.event(EV_KEY, BTN_A, 1);
    pad.event(EV_KEY, BTN_B, 1);
    pad.event(EV_ABS, ABS_Z, 1023);
    pad.report();
    replace.event(EV_KEY, BTN_X, 1);
    replace.report();
    run.pump();
    run.digital(0u, true);
    run.digital(1u, true);
    run.analog(16u, 1.0f);
    run.empty();
    const auto press = [&](const std::uint64_t token)
    {
        SInputEvent event;
        TEST_EXPECT(ctx, (other.reader.next(event) == EInputRead::record));
        SDigitalAction payload;
        std::memcpy(&payload, event.action.payload, sizeof(payload));
        TEST_EXPECT(ctx, ((other.reader.validate(event) == EInputValidation::current) && (event.device == token) &&
            (event.generation == peer.action_generation) && (event.action.kind == EActionKind::digital) &&
            (event.action.subject == 102u) && (payload.active == 1u)));
        return event;
    };
    const SInputEvent held = press(removed);
    other.cancellations = 0u;

    //  Lose an active device with another press queued. The survivor
    //  changes only its stick while holding both buttons and the trigger.
    replace.event(EV_KEY, BTN_Y, 1);
    replace.report();
    replace.events = POLLHUP | POLLIN;
    replace.absent = true;
    pad.event(EV_ABS, ABS_X, 32767);
    pad.report();
    SCatalogueSnapshot snapshot = evdev_scan(fixture, run.catalogue, false);
    controller_settle(fixture, other);
    other.drain(fixture);
    run.analog(14u, 1.0f);
    run.empty();
    TEST_EXPECT(ctx, ((snapshot.count == 1u) && (replace.closes == 1u) && !peer.device &&
        (peer.controller_state == EControllerState::disconnected) && (other.cancellations == k_actions) &&
        (other.reader.validate(held) == EInputValidation::stale) && !other.records && !peer.pending));
    const std::uint64_t disconnected = peer.action_generation;
    TEST_EXPECT(ctx, ((survivor.device == device) && (survivor.action_generation == generation)));

    //  Complete the rescan with another pad at the old path. Neither
    //  arrival nor its held controls can claim the disconnected pipe.
    ++replace.incarnation;
    replace.absent = false;
    replace.absolute[ABS_X].value = 32767;
    pad.event(EV_ABS, ABS_X, -32768);
    pad.report();
    snapshot = evdev_scan(fixture, run.catalogue);
    const std::uint64_t replacement = SPlatformInputTestAccess::device(*fixture.runtime, 3u);
    run.analog(14u, -1.0f);
    run.empty();
    SInputEvent event;
    TEST_EXPECT(ctx, (other.reader.next(event) == EInputRead::empty));
    TEST_EXPECT(ctx, ((snapshot.count == 2u) && !snapshot.error && replacement && (replacement != removed) &&
        (replacement != device) && !peer.device && (peer.action_generation == disconnected) && (replace.opens == 2u)));

    replace.after_axis = [](tests::SEvdevNode& node, const unsigned axis)
    {
        if (axis != ABS_X) return;
        node.event(EV_ABS, ABS_X, ((node.samples & 1u) ? 16000 : 24000));
        node.report();
    };
    const unsigned samples = replace.samples;
    const std::uint64_t assign = fixture.submit(ECommand::assign_device,
        SAssignDevice{ other.view->connection, replacement, disconnected });
    controller_settle(fixture, other);
    other.drain(fixture);
    replace.after_axis = nullptr;
    TEST_EXPECT(ctx, ((fixture.terminal(assign) == EServiceStatus::success) && (peer.device == replacement) &&
        !peer.ingress_pending && !peer.pending && !peer.ingress_loss && !other.records && (replace.samples > samples)));
    replace.event(EV_KEY, BTN_X, 0);
    replace.event(EV_ABS, ABS_X, 18000);
    replace.report();
    replace.event(EV_KEY, BTN_X, 1);
    replace.report();
    pad.event(EV_KEY, BTN_A, 0);
    pad.event(EV_KEY, BTN_B, 0);
    pad.event(EV_ABS, ABS_X, 0);
    pad.event(EV_ABS, ABS_Z, 0);
    pad.report();
    run.pump();
    (void)press(replacement);
    TEST_EXPECT(ctx, (other.reader.next(event) == EInputRead::empty));
    run.digital(0u, false);
    run.digital(1u, false);
    run.analog(14u, 0.0f);
    run.analog(16u, 0.0f);
    run.empty();
    TEST_EXPECT(ctx, ((survivor.device == device) && (survivor.action_generation == generation) &&
        !survivor.ingress_loss && !survivor.action_loss && !pad.closes && !fixture.progress.work_pending));
}

//  Charge each clock check enough to split the ordinary controller
//  mapping across service calls, even on an otherwise empty desktop.
static constexpr std::uint64_t k_split_charge_ns = 14000u;

static void evdev_cadence(TTestContext& ctx, const bool split)
{
    SEvdevRun run{ ctx };
    run.pad.dualsense();
    if (!run.start()) return;
    const SInputSnapshot& state = run.use.reader.snapshot();
    const std::uint64_t generation = state.action_generation;
    const std::uint64_t start = run.fixture.clock.time;
    const CInputConnection& connection = *SPlatformInputTestAccess::connection(*run.fixture.runtime, run.use.view->connection);
    run.fixture.clock.charge = split ? k_split_charge_ns : 0u;
    unsigned reports = 0u, records = 0u, splits = 0u, stranded = 0u;
    //  Supply 250 reports/s. Honour immediate work between 120 Hz
    //  opportunities, including completion of a suspended mapping.
    for (unsigned tick = 1u; tick <= 120u; ++tick)
    {
        const std::uint64_t elapsed = (tick * UINT64_C(1000000000)) / 120u;
        TEST_EXPECT(ctx, (run.fixture.clock.time <= (start + elapsed)));
        run.fixture.clock.time = std::max(run.fixture.clock.time, (start + elapsed));
        while (((reports + 1u) * 4000000u) <= elapsed)
        {
            ++reports;
            run.pad.event(EV_ABS, ABS_X, ((reports & 1u) ? 255 : 0));
            const unsigned stamp = 50000u + (reports * 4000u);
            run.pad.report((10u + (stamp / 1000000u)), (stamp % 1000000u));
        }
        for (unsigned step = 0u; step < 16u; ++step)
        {
            const std::uint64_t now = 50000000u + (run.fixture.clock.time - start);
            run.calls.now = { static_cast<time_t>(10u + (now / 1000000000u)), static_cast<long>(now % 1000000000u) };
            const bool mapping = connection.mapper().pending();
            run.fixture.step();
            if (mapping && !connection.mapper().pending())
            {
                ++splits;
                TEST_EXPECT(ctx, run.fixture.progress.work_pending);
            }
            if (!run.fixture.progress.work_pending) break;
        }
        TEST_EXPECT(ctx, !run.fixture.progress.work_pending);
        for (unsigned count = 0u; count < 4u; ++count)
        {
            SInputEvent event;
            const EInputRead result = run.use.reader.next(event);
            if (result == EInputRead::empty) break;
            if (result != EInputRead::record)
            {
                run.use.drain(run.fixture);
                SBoundaryReady ready;
                if (run.use.reader.boundary_ready(ready)) run.use.acknowledge(run.fixture);
                break;
            }
            ++records;
            SVectorAction value;
            std::memcpy(&value, event.action.payload, sizeof(value));
            TEST_EXPECT(ctx, ((run.use.reader.validate(event) == EInputValidation::current) &&
                (event.action.subject == 114u) && (event.action.kind == EActionKind::vector) &&
                (event.action.time_ns == (10050000000u + (records * 4000000u))) &&
                (value.x == ((records & 1u) ? 1.0f : -1.0f)) && (value.y == 0.0f)));
        }
        if (records != reports) ++stranded;
    }
    run.fixture.clock.charge = 0u;
    TEST_EXPECT(ctx, ((reports == 250u) && (records == reports) && !stranded && !state.ingress_loss &&
        !state.action_loss && (state.action_generation == generation) && !run.fixture.progress.work_pending));
    TEST_EXPECT(ctx, (split ? (splits == reports) : !splits));
    run.empty();
}

static void evdev_cancel_continuation(TTestContext& ctx, const bool release)
{
    SEvdevRun run{ ctx };
    if (!run.start()) return;
    SFixture& fixture = run.fixture;
    const CInputConnection& connection = *SPlatformInputTestAccess::connection(*fixture.runtime, run.use.view->connection);
    run.pad.event(EV_KEY, BTN_A, 1);
    run.pad.report();
    run.pad.event(EV_KEY, BTN_A, 0);
    run.pad.report();
    //  Start with the controller first so a command on the following
    //  turn will precede the next controller and mapper visits.
    SPlatformInputTestAccess::late_dispatch(*fixture.runtime);
    fixture.clock.charge = k_split_charge_ns;
    fixture.step();
    fixture.clock.charge = 0u;
    TEST_EXPECT(ctx, (connection.mapper().pending() && fixture.progress.work_pending && run.pad.events_in.empty()));
    const unsigned reads = run.pad.reads;
    if (release)
    {
        const std::uint64_t request = fixture.submit(ECommand::assign_device,
            SAssignDevice{ run.use.view->connection, k_unassigned_device, connection.snapshot().action_generation });
        fixture.step();
        TEST_EXPECT(ctx, ((fixture.terminal(request) == EServiceStatus::success) && !connection.snapshot().device));
    }
    else fixture.runtime->input_focus(false);
    run.settle();
    TEST_EXPECT(ctx, ((run.pad.reads == reads) && !fixture.progress.work_pending && !connection.mapper().pending() &&
        !run.use.records && !run.use.reader.snapshot().ingress_loss));
    run.empty();
}

enum class ERemoval { held, readable_hangup, read_error, buffered, mapping, published, delivered };

static void evdev_removal(TTestContext& ctx, const ERemoval removal, const int syn_value = 0)
{
    SEvdevRun run{ ctx };
    if (!run.start()) return;
    SFixture& fixture = run.fixture;
    tests::SEvdevNode& pad = run.pad;
    const CInputConnection& connection = *SPlatformInputTestAccess::connection(*fixture.runtime, run.use.view->connection);
    const auto release = [&]
    {
        pad.event(EV_KEY, BTN_A, 0);
        pad.report(10, 50000);
        pad.events_in.back().value = syn_value;
    };
    pad.event(EV_KEY, BTN_A, 1);
    pad.report();
    if (removal == ERemoval::buffered) release();
    fixture.step();
    const SInputEvent held = run.digital(0u, true);
    run.empty();
    TEST_EXPECT(ctx, (pad.events_in.empty() && (pad.event_reads == 1u)));
    if ((removal != ERemoval::held) && (removal != ERemoval::buffered)) release();
    if (removal == ERemoval::mapping)
    {
        //  Interrupt mapping after the complete key-up report has been
        //  read but before the first action can be published.
        SPlatformInputTestAccess::late_dispatch(*fixture.runtime);
        fixture.clock.charge = k_split_charge_ns << 1u;
        fixture.step();
        fixture.clock.charge = 0u;
        TEST_EXPECT(ctx, (connection.mapper().pending() && (pad.event_reads == 2u) && pad.events_in.empty()));
        run.empty();
    }
    const bool published = (removal == ERemoval::published) || (removal == ERemoval::delivered);
    if (published) fixture.step();
    SInputEvent up;
    if (removal == ERemoval::delivered)
    {
        //  A valid report can precede the first observable disconnect.
        up = run.digital(0u, false, 10050000000u);
        run.empty();
        TEST_EXPECT(ctx, ((up.device == held.device) && (up.generation == held.generation) &&
            (up.action.sequence == (held.action.sequence + 1u))));
        fixture.clock.time += 17000000u;
        run.calls.now.tv_nsec += 17000000;
    }
    const std::uint64_t committed = connection.snapshot().committed;
    TEST_EXPECT(ctx, ((committed == (held.action.sequence + (published ? 1u : 0u))) &&
        (connection.snapshot().device == held.device) && (connection.snapshot().action_generation == held.generation)));
    const unsigned reads = pad.reads;
    const unsigned batches = pad.event_reads;
    pad.absent = true;
    if (removal == ERemoval::read_error)
    {
        //  The poll succeeds, then the file disappears at read time.
        pad.read_error = ENODEV;
    }
    else
    {
        pad.events = (removal == ERemoval::readable_hangup) ? (POLLIN | POLLHUP) : POLLHUP;
    }
    fixture.step();
    SInputEvent event;
    TEST_EXPECT(ctx, ((run.use.reader.next(event) == EInputRead::cancelled) && (run.use.reader.take_cancellation() == k_actions)));
    const SInputSnapshot& state = run.use.reader.snapshot();
    //  Count committed records as well as visible ones. A stale release
    //  would otherwise be discarded by the reader at the new generation.
    TEST_EXPECT(ctx, (!state.device && (state.controller_state == EControllerState::disconnected) &&
        (state.action_reasons == static_cast<unsigned>(EReason::disconnected)) &&
        (state.action_generation == (held.generation + 1u)) && (state.committed == (committed + 1u)) &&
        (state.pending == k_actions) && !state.ingress_loss && !state.action_loss && !connection.mapper().pending()));
    TEST_EXPECT(ctx, ((run.use.reader.next(event) == EInputRead::boundary) &&
        (run.use.reader.validate(held) == EInputValidation::stale)));
    if (removal == ERemoval::delivered)
    {
        TEST_EXPECT(ctx, (run.use.reader.validate(up) == EInputValidation::stale));
    }
    run.empty();
    run.use.acknowledge(fixture);
    run.pump();
    run.empty();
    TEST_EXPECT(ctx, (!state.pending && !state.device && (state.committed == (committed + 1u)) &&
        (pad.reads == (reads + ((removal == ERemoval::read_error) ? 1u : 0u))) && (pad.event_reads == batches) &&
        (pad.closes == 1u) && !pad.active && !fixture.progress.work_pending));
}

static void evdev_pressure(TTestContext& ctx)
{
    using platform::runtime::EInputAdmission;
    using platform::runtime::EObservationKind;
    using platform::runtime::SInputObservation;

    SEvdevRun run{ ctx };
    run.calls.count = 4u;
    if (!run.prepare(tests::input_schema()) || !run.connect())
    {
        return;
    }
    SFixture& fixture = run.fixture;
    SUse peers[3], desktop;
    for (SUse& peer : peers)
    {
        if (!peer.acquire(fixture, EConnection::controller, false, run.installation, 8u, 4u))
        {
            return;
        }
        peer.activate(fixture);
        controller_settle(fixture, peer);
        peer.drain(fixture);
        TEST_EXPECT(ctx, (peer.reader.snapshot().device && !peer.reader.snapshot().ingress_pending));
    }
    if (!desktop.acquire(fixture, EConnection::desktop, false, run.installation, 3u, 4u))
    {
        return;
    }
    desktop.activate(fixture);
    SInputObservation key;
    key.device = 11u;
    key.ordinal = 1u;
    key.time_ns = 100u;
    key.baseline = true;
    key.kind = EObservationKind::snapshot;
    key.count = 1u;
    key.controls[0].control = 1u;
    TEST_EXPECT(ctx, (fixture.runtime->input_observation(desktop.view->connection, key) == EInputAdmission::accepted));
    run.pump();
    key.baseline = false;

    //  Charge the full controller slice on each native read. Exactly
    //  one file gets a turn each time, resuming at the following file.
    for (unsigned index = 0u; index < 4u; ++index) run.calls.nodes[index].report();
    run.calls.advance_on_read = &fixture.clock.time;
    for (unsigned turn = 0u; turn < 4u; ++turn)
    {
        const std::uint64_t before = fixture.clock.time;
        fixture.step();
        TEST_EXPECT(ctx, (((fixture.clock.time - before) == 500000u) && fixture.progress.work_pending));
    }
    run.calls.advance_on_read = nullptr;
    for (unsigned index = 0u; index < 4u; ++index)
    {
        TEST_EXPECT(ctx, run.calls.nodes[index].events_in.empty());
    }
    run.pump();
    TEST_EXPECT(ctx, !fixture.progress.work_pending);

    //  Three continuous sources beside a quiet controller and desktop.
    //  Leave only the first pipe undrained until its real action ring fills.
    constexpr unsigned k_turns = k_action_capacity + 16u;
    const auto move = [&](const unsigned index, const bool active)
    {
        tests::SEvdevNode& pad = run.calls.nodes[index];
        pad.event(EV_ABS, ABS_X, (active ? 32767 : 0));
        pad.report();
    };
    const SInputSnapshot& blocked = SPlatformInputTestAccess::connection(*fixture.runtime, run.use.view->connection)->snapshot();
    const std::uint64_t device = blocked.device;
    unsigned quiet = 0u;
    for (unsigned turn = 0u; turn < k_turns; ++turn)
    {
        const bool active = !(turn & 1u);
        ++key.ordinal;
        ++key.time_ns;
        key.controls[0].x = active ? 1.0f : 0.0f;
        TEST_EXPECT(ctx, (fixture.runtime->input_observation(desktop.view->connection, key) == EInputAdmission::accepted));
        for (unsigned index = 0u; index < 3u; ++index) move(index, active);
        if (!(turn & 15u))
        {
            move(3u, !(quiet & 1u));
            ++quiet;
        }
        unsigned reads = 0u;
        for (unsigned index = 0u; index < 4u; ++index) reads += run.calls.nodes[index].reads;
        fixture.step();
        unsigned total = 0u;
        for (unsigned index = 0u; index < 4u; ++index) total += run.calls.nodes[index].reads;
        TEST_EXPECT(ctx, ((total - reads) <= 8u));
        for (SUse& peer : peers) peer.drain(fixture);
        desktop.drain(fixture);
        TEST_EXPECT(ctx, ((desktop.records == (turn + 1u)) && (peers[0].records == (turn + 1u)) &&
            (peers[1].records == (turn + 1u)) && (peers[2].records == quiet)));
    }
    const unsigned reads = run.pad.reads;
    run.pump();
    TEST_EXPECT(ctx, ((blocked.device == device) && (blocked.action_loss == 1u) && (blocked.pending & k_actions) &&
        (run.pad.reads == reads) && !run.pad.events_in.empty() && !fixture.progress.work_pending));

    //  Add a fifth device while the full pipe cannot post its marker.
    //  Pause with a live candidate and unfinished scan, then stop without
    //  waiting for the reader, for another discovery step or for a report.
    run.calls.count = 5u;
    run.calls.range_interrupts = 100000u;
    fixture.clock.time += 500000000u;
    fixture.step();
    TEST_EXPECT(ctx, (fixture.progress.work_pending && run.calls.directory && run.calls.nodes[4].active &&
        ((100000u - run.calls.range_interrupts) <= 64u) && (run.pad.reads == reads)));
    run.stop();
    TEST_EXPECT(ctx, (blocked.phase == EPhase::closing));
}

static void evdev_stop_pending(TTestContext& ctx)
{
    {
        SEvdevRun run{ ctx };
        run.calls.range_interrupts = 100000u;
        if (!run.prepare(tests::controller_schema()))
        {
            return;
        }
        TEST_EXPECT(ctx, (run.calls.directory && run.pad.active && !run.pad.samples));
        run.stop();
    }
    {
        SEvdevRun run{ ctx };
        if (!run.start()) return;
        run.pad.event(EV_SYN, SYN_DROPPED, 0);
        run.pad.event(EV_KEY, BTN_A, 1);
        run.settle();
        const SInputSnapshot& state = run.use.reader.snapshot();
        TEST_EXPECT(ctx, (state.ingress_pending && (state.ingress_loss == 1u) &&
            !state.pending && !run.use.records && !run.fixture.progress.work_pending));
        const unsigned reads = run.pad.reads;
        run.stop();
        TEST_EXPECT(ctx, ((reads == run.pad.reads) && (run.pad.closes == 1u)));
    }
}
#endif

void controller_catalogue_and_claims(TTestContext& ctx)
{
    SFixture fixture{ ctx };
    SCatalogue catalogue;
    TEST_EXPECT(ctx, catalogue.acquire(fixture));
    if (!catalogue.view) return;
    SCatalogueSnapshot empty;
    TEST_EXPECT(ctx, (catalogue.view->state->read(empty) == EStateRead::success));
    TEST_EXPECT(ctx, ((empty.backend == EControllerBackend::ready) && !empty.count &&
        (catalogue.view->pipe_capacity == 4u) && (catalogue.view->device_capacity == 16u)));
    SUse first, second, third, fourth;
    if (!first.acquire(fixture, EConnection::controller))
    {
        return;
    }
    first.activate(fixture);
    SInputEndpointV4 wrong_clock = *first.view;
    wrong_clock.clock = EClock::awake_nanoseconds;
    TEST_EXPECT(ctx, !wrong_clock.is_valid());
    TEST_EXPECT(ctx, !first.reader.snapshot().device);
    for (std::uint32_t slot = 0u; slot < 3u; ++slot) fixture.controllers.attach(*fixture.runtime, slot, 100u + slot);
    const std::uint64_t one = SPlatformInputTestAccess::device(*fixture.runtime, 100u);
    const std::uint64_t two = SPlatformInputTestAccess::device(*fixture.runtime, 101u);
    const std::uint64_t three = SPlatformInputTestAccess::device(*fixture.runtime, 102u);
    TEST_EXPECT(ctx, (one && two && three && (one != two) && (two != three)));
    first.drain(fixture);
    TEST_EXPECT(ctx, !first.reader.snapshot().device); // Arrival does not auto-fill an existing slot.
    const std::uint64_t stale = fixture.submit(ECommand::enumerate_device, SEnumerateDevice{ catalogue.borrow.borrow, empty.revision });
    fixture.step();
    TEST_EXPECT(ctx, (fixture.terminal(stale) == EServiceStatus::stale));
    SCatalogueSnapshot current;
    TEST_EXPECT(ctx, (catalogue.view->state->read(current) == EStateRead::success));
    const std::uint64_t query = fixture.submit(ECommand::enumerate_device, SEnumerateDevice{ catalogue.borrow.borrow, current.revision });
    const std::uint64_t foreign = fixture.submit(ECommand::enumerate_device, SEnumerateDevice{ catalogue.borrow.borrow, current.revision }, true);
    fixture.step();
    TEST_EXPECT(ctx, ((fixture.terminal(query) == EServiceStatus::success) && (fixture.terminal(foreign) == EServiceStatus::invalid_request)));
    SDeviceResult result;
    for (std::uint32_t index = 0u; index < fixture.history_count; ++index)
    {
        const ServiceReply& reply = fixture.history[index].reply;
        if ((reply.request.value == query) && (reply.payload_size == sizeof(result))) std::memcpy(&result, reply.payload, sizeof(result));
    }
    TEST_EXPECT(ctx, ((result.device == one) && (result.flags == k_device_eligible)));
    //  Hold an enumeration completion across the claim change. Its copied result
    //  must retain the revision and availability that were actually enumerated.
    fixture.completion_busy = true;
    const std::uint64_t retained = fixture.submit(ECommand::enumerate_device,
        SEnumerateDevice{ catalogue.borrow.borrow, current.revision });
    fixture.step();
    const std::uint64_t assign = fixture.submit(ECommand::assign_device,
        SAssignDevice{ first.view->connection, one, first.reader.snapshot().action_generation });
    fixture.step();
    fixture.completion_busy = false;
    fixture.step();
    TEST_EXPECT(ctx, (fixture.terminal(assign) == EServiceStatus::success));
    bool retained_found = false;
    for (std::uint32_t index = 0u; index < fixture.history_count; ++index)
    {
        const ServiceReply& reply = fixture.history[index].reply;
        if ((reply.request.value == retained) && (reply.payload_size == sizeof(result)))
        {
            std::memcpy(&result, reply.payload, sizeof(result));
            retained_found = true;
        }
    }
    TEST_EXPECT(ctx, (retained_found && (result.revision == current.revision) &&
        (result.device == one) && (result.flags == k_device_eligible)));
    controller_settle(fixture, first);
    TEST_EXPECT(ctx, (first.reader.snapshot().device == one));
    if (!second.acquire(fixture, EConnection::controller, true))
    {
        return;
    }
    second.activate(fixture);
    if (!third.acquire(fixture, EConnection::controller, false, {}, 1u, 1u, three))
    {
        return;
    }
    third.activate(fixture);
    controller_settle(fixture, second);
    controller_settle(fixture, third);
    TEST_EXPECT(ctx, ((second.reader.snapshot().device == two) && (third.reader.snapshot().device == three)));
    const std::uint64_t occupied = fixture.submit(ECommand::acquire_controller, SAcquireController{ { 2u }, one, 1u, 1u });
    fixture.step();
    TEST_EXPECT(ctx, (fixture.terminal(occupied) == EServiceStatus::occupied));
    if (!fourth.acquire(fixture, EConnection::controller, false, {}, 1u, 1u, k_unassigned_device))
    {
        return;
    }
    fourth.activate(fixture);
    const std::uint64_t full = fixture.submit(ECommand::acquire_controller, SAcquireController{ { 2u }, 0u, 1u, 1u });
    fixture.step();
    TEST_EXPECT(ctx, (fixture.terminal(full) == EServiceStatus::busy));
    const std::uint64_t independent = second.reader.snapshot().action_generation;
    fixture.runtime->controller_departed(100u);
    fixture.controllers.attach(*fixture.runtime, 0u, 100u); // Reused native identity still gets a new public instance.
    const std::uint64_t replacement = SPlatformInputTestAccess::device(*fixture.runtime, 100u);
    TEST_EXPECT(ctx, (replacement && (replacement != one)));
    controller_settle(fixture, first);
    second.drain(fixture);
    TEST_EXPECT(ctx, (!first.reader.snapshot().device && (first.reader.snapshot().controller_state == EControllerState::disconnected) &&
        (second.reader.snapshot().action_generation == independent) && (second.reader.snapshot().device == two)));
    const std::uint64_t old = fixture.submit(ECommand::assign_device,
        SAssignDevice{ first.view->connection, one, first.reader.snapshot().action_generation });
    fixture.step();
    TEST_EXPECT(ctx, (fixture.terminal(old) == EServiceStatus::stale));
    const std::uint64_t reassign = fixture.submit(ECommand::assign_device,
        SAssignDevice{ first.view->connection, replacement, first.reader.snapshot().action_generation });
    fixture.step();
    TEST_EXPECT(ctx, (fixture.terminal(reassign) == EServiceStatus::success));
    controller_settle(fixture, first);
    TEST_EXPECT(ctx, (first.reader.snapshot().device == replacement));
    for (std::uint32_t slot = 3u; slot < k_device_capacity; ++slot) fixture.controllers.attach(*fixture.runtime, slot, 100u + slot);
    platform::native::SControllerInfo extra;
    extra.device = 999u;
    fixture.runtime->controller_arrived(extra);
    TEST_EXPECT(ctx, (catalogue.view->state->read(current) == EStateRead::success));
    TEST_EXPECT(ctx, ((current.count == k_device_capacity) && current.overflow && !SPlatformInputTestAccess::device(*fixture.runtime, 999u)));
    first.drain(fixture);
    TEST_EXPECT(ctx, (first.reader.snapshot().device == replacement));
    // A closing pipe retains its claim and capacity until consumer quiescence.
    const SConnectionToken first_token = first.view->connection;
    first.reader.close();
    fixture.router.release_borrow(fixture.client, { fixture.route, first.borrow.borrow });
    fixture.step();
    CInputConnection* const closing = SPlatformInputTestAccess::connection(*fixture.runtime, first_token);
    TEST_EXPECT(ctx, (closing && (closing->snapshot().phase == EPhase::closing) && (closing->snapshot().device == replacement)));
    fixture.router.quiesce_borrow(fixture.client, { fixture.route, first.borrow.borrow });
    for (unsigned step = 0u; step < 8u; ++step) fixture.step();
    TEST_EXPECT(ctx, !SPlatformInputTestAccess::connection(*fixture.runtime, first_token));
}

void controller_source_history(TTestContext& ctx)
{
    SFixture fixture{ ctx, false };
    const CAssetId source = fixture.schema_source();
    const std::uint64_t install = fixture.submit(ECommand::install_configuration, SInstallConfiguration{ source });
    for (unsigned step = 0u; !installation_token(fixture, install).value && (step < 20000u); ++step) fixture.step();
    const SInstallationToken installation = installation_token(fixture, install);
    TEST_EXPECT(ctx, installation.value);
    fixture.controllers.attach(*fixture.runtime, 0u, 201u);
    fixture.controllers.attach(*fixture.runtime, 1u, 202u);
    SUse first, second;
    if (!first.acquire(fixture, EConnection::controller, false, installation, 8u, 4u))
    {
        return;
    }
    first.activate(fixture);
    if (!second.acquire(fixture, EConnection::controller, true, installation, 8u, 4u))
    {
        return;
    }
    second.activate(fixture);
    controller_settle(fixture, first);
    controller_settle(fixture, second);
    const std::uint64_t other_generation = second.reader.snapshot().action_generation;
    platform::native::SControllerReading sample;
    sample.time_ns = 10u;
    sample.left_x = 0.8f;
    const auto observe = [&](const bool available, const std::uint64_t time, const float x)
    {
        sample.time_valid = available;
        sample.time_ns = time;
        sample.left_x = x;
        fixture.controllers.sample(0u, sample);
        for (unsigned step = 0u; step < 12u; ++step) fixture.step();
        SInputEvent captured;
        bool found = false;
        for (unsigned step = 0u; step < 32u; ++step)
        {
            SInputEvent event;
            const EInputRead read = first.reader.next(event);
            if (read == EInputRead::empty) break;
            if (read == EInputRead::record)
            {
                captured = event;
                found = true;
            }
        }
        TEST_EXPECT(ctx, found);
        TEST_EXPECT(ctx, ((captured.action.time_ns == (available ? time : 0u)) &&
            (((captured.action.flags & k_no_source_time) == 0u) == available) && captured.device && captured.clock_domain && captured.clock_epoch));
        return captured;
    };
    const SInputEvent a = observe(true, 10u, 0.8f);
    const SInputEvent b = observe(true, 10u, 0.5f); // Tied timestamps still preserve source order.
    const SInputEvent c = observe(false, 0u, 0.3f);
    const SInputEvent d = observe(true, 11u, 0.7f);
    TEST_EXPECT(ctx, ((a.action.sequence < b.action.sequence) && (b.action.sequence < c.action.sequence) &&
        (c.action.sequence < d.action.sequence)));
    fixture.clock.time = 777u;
    sample.time_ns = 12u;
    fixture.controllers.sample(0u, sample); // Unchanged controls still update receipt diagnostics.
    for (unsigned step = 0u; step < 12u; ++step) fixture.step();
    first.drain(fixture);
    TEST_EXPECT(ctx, (first.reader.snapshot().receipt_awake_ns == 777u));
    fixture.controllers.devices[0].history_lost = true;
    fixture.step();
    controller_settle(fixture, first);
    TEST_EXPECT(ctx, ((first.reader.snapshot().device == a.device) && first.reader.snapshot().ingress_loss));
    second.drain(fixture);
    TEST_EXPECT(ctx, (second.reader.snapshot().action_generation == other_generation));
    // A clock reset crosses a boundary and permits a smaller source timestamp.
    fixture.controllers.devices[0].info.clock_epoch = 2u;
    fixture.controllers.devices[0].latest = {};
    fixture.runtime->controller_arrived(fixture.controllers.devices[0].info);
    controller_settle(fixture, first);
    TEST_EXPECT(ctx, ((first.reader.snapshot().clock_epoch == 2u) && (first.reader.validate(d) == EInputValidation::stale)));
    (void)observe(true, 1u, 0.5f);
    // A backwards timestamp without an epoch change is an explicit source fault.
    sample.time_ns = 0u;
    sample.left_x = 0.9f;
    fixture.controllers.sample(0u, sample);
    controller_settle(fixture, first);
    TEST_EXPECT(ctx, (!first.reader.snapshot().device && (first.reader.snapshot().controller_state == EControllerState::invalid_sample)));
    second.drain(fixture);
    TEST_EXPECT(ctx, ((second.reader.snapshot().device != 0u) && (second.reader.snapshot().action_generation == other_generation)));
    CInputConnection& survivor = *SPlatformInputTestAccess::connection(*fixture.runtime, second.view->connection);
    const std::uint64_t retained_device = survivor.snapshot().device;
    SInputPublicationTestAccess::revision(SPlatformInputTestAccess::publication(survivor), 0xfffffffcu);
    sample.time_ns = 20u;
    fixture.controllers.sample(1u, sample);
    fixture.step();
    TEST_EXPECT(ctx, ((survivor.snapshot().phase == EPhase::closing) && (survivor.snapshot().device == retained_device)));
    TEST_EXPECT(ctx, !survivor.assign(0u, 0u, 0u, EControllerState::unassigned, EReason::assignment));
    TEST_EXPECT(ctx, (survivor.snapshot().device == retained_device));
}

void controller_parallel_recovery(TTestContext& ctx)
{
    SFixture fixture{ ctx, false };
    const CAssetId source = fixture.schema_source();
    fixture.source = tests::controller_schema();
    const std::uint64_t install = fixture.submit(ECommand::install_configuration, SInstallConfiguration{ source });
    for (unsigned step = 0u; !installation_token(fixture, install).value && (step < 20000u); ++step) fixture.step();
    const SInstallationToken installation = installation_token(fixture, install);
    TEST_EXPECT(ctx, installation.value);
    fixture.controllers.attach(*fixture.runtime, 0u, 301u);
    fixture.controllers.attach(*fixture.runtime, 1u, 302u);
    SUse first, second;
    if (!first.acquire(fixture, EConnection::controller, false, installation, 8u, 4u) ||
        !second.acquire(fixture, EConnection::controller, false, installation, 8u, 5u))
    {
        return;
    }
    first.activate(fixture);
    second.activate(fixture);
    controller_settle(fixture, first);
    controller_settle(fixture, second);
    platform::native::SControllerReading sample;
    for (unsigned report = 0u; report < 16u; ++report)
    {
        sample.time_ns = report + 1u;
        sample.buttons = (report & 1u) ? 0u : 0x3fffu;
        sample.left_x = (report & 1u) ? 0.0f : 0.8f;
        fixture.controllers.sample(0u, sample);
        fixture.controllers.sample(1u, sample);
    }
    for (unsigned step = 0u; step < 128u; ++step) fixture.step();
    first.drain(fixture);
    second.drain(fixture);
    TEST_EXPECT(ctx, ((first.records >= 200u) && (second.records >= 200u) &&
        (first.reader.snapshot().context == 4u) && (second.reader.snapshot().context == 5u)));
    const std::uint64_t original_device = first.reader.snapshot().device;
    const std::uint64_t generation = first.reader.snapshot().action_generation;
    const std::uint64_t context = fixture.submit(ECommand::select_context, SSelectContext{ first.view->connection, 5u });
    const std::uint64_t stale = fixture.submit(ECommand::assign_device, SAssignDevice{ first.view->connection, k_unassigned_device, generation });
    fixture.step();
    TEST_EXPECT(ctx, ((fixture.terminal(context) == EServiceStatus::success) && (fixture.terminal(stale) == EServiceStatus::stale)));
    controller_settle(fixture, first);
    TEST_EXPECT(ctx, (first.reader.snapshot().device == original_device));
    //  Both sources remain held throughout focus loss. The returning baseline
    //  must suppress them until a subsequent neutral report and fresh input.
    fixture.controllers.delay_resume = true;
    fixture.runtime->input_focus(false);
    sample.time_ns = 100u;
    sample.buttons = 1u;
    sample.left_x = 0.8f;
    fixture.controllers.sample(0u, sample);
    fixture.controllers.sample(1u, sample);
    //  No pump separates loss and return: the adapter must still see both.
    fixture.runtime->input_focus(true);
    TEST_EXPECT(ctx, (fixture.controllers.devices[0].baseline_wait && fixture.controllers.devices[1].baseline_wait));
    for (unsigned step = 0u; step < 16u; ++step) fixture.step();
    first.drain(fixture);
    second.drain(fixture);
    TEST_EXPECT(ctx, ((first.reader.snapshot().ingress_pending & k_actions) && (second.reader.snapshot().ingress_pending & k_actions)));
    fixture.controllers.devices[0].baseline_wait = false;
    controller_settle(fixture, first);
    second.drain(fixture);
    TEST_EXPECT(ctx, (!(first.reader.snapshot().ingress_pending & k_actions) && (second.reader.snapshot().ingress_pending & k_actions)));
    fixture.controllers.devices[1].baseline_wait = false;
    controller_settle(fixture, second);
    const unsigned before_first = first.records, before_second = second.records;
    sample.time_ns = 101u;
    fixture.controllers.sample(0u, sample);
    fixture.controllers.sample(1u, sample);
    for (unsigned step = 0u; step < 16u; ++step) fixture.step();
    first.drain(fixture);
    second.drain(fixture);
    TEST_EXPECT(ctx, ((first.records == before_first) && (second.records == before_second)));
    sample.time_ns = 102u;
    sample.buttons = 0u;
    sample.left_x = 0.0f;
    fixture.controllers.sample(0u, sample);
    fixture.controllers.sample(1u, sample);
    for (unsigned step = 0u; step < 16u; ++step) fixture.step();
    sample.time_ns = 103u;
    sample.buttons = 1u;
    sample.left_x = 0.8f;
    fixture.controllers.sample(0u, sample);
    fixture.controllers.sample(1u, sample);
    for (unsigned step = 0u; step < 16u; ++step) fixture.step();
    first.drain(fixture);
    second.drain(fixture);
    TEST_EXPECT(ctx, ((first.records > before_first) && (second.records > before_second)));
    fixture.runtime->controller_backend(EControllerBackend::failed, 99u);
    controller_settle(fixture, first);
    controller_settle(fixture, second);
    TEST_EXPECT(ctx, (!first.reader.snapshot().device && !second.reader.snapshot().device &&
        (first.reader.snapshot().controller_state == EControllerState::unavailable) &&
        (second.reader.snapshot().controller_state == EControllerState::unavailable)));
}

void controller_eligibility_edges(TTestContext& ctx)
{
    SFixture fixture{ ctx };
    fixture.runtime->input_focus(false);
    SCatalogue catalogue;
    TEST_EXPECT(ctx, catalogue.acquire(fixture));
    TEST_EXPECT(ctx, (!fixture.controllers.eligible && (fixture.controllers.eligibility_calls == 1u)));
    fixture.runtime->input_focus(true);
    fixture.runtime->input_focus(false);
    fixture.runtime->input_focus(true);
    TEST_EXPECT(ctx, (fixture.controllers.eligible && (fixture.controllers.eligibility_calls == 4u)));
    fixture.runtime->enter_modal(false);
    fixture.runtime->enter_modal(true);
    fixture.runtime->input_focus(false);
    fixture.runtime->leave_modal(true);
    fixture.runtime->leave_modal(false);
    TEST_EXPECT(ctx, (!fixture.controllers.eligible && (fixture.controllers.eligibility_calls == 5u)));
    fixture.runtime->input_focus(true);
    fixture.runtime->input_focus(true);
    TEST_EXPECT(ctx, (fixture.controllers.eligible && (fixture.controllers.eligibility_calls == 6u)));
}

void controller_unavailable_and_catalogue_retirement(TTestContext& ctx)
{
    SFixture fixture{ ctx };
    fixture.controllers.available = false;
    SCatalogue catalogue;
    TEST_EXPECT(ctx, catalogue.acquire(fixture));
    if (!catalogue.view) return;
    SCatalogueSnapshot snapshot;
    TEST_EXPECT(ctx, (catalogue.view->state->read(snapshot) == EStateRead::success));
    TEST_EXPECT(ctx, ((snapshot.backend == EControllerBackend::unavailable) && !snapshot.count));
    fixture.runtime->input_focus(false);
    fixture.runtime->input_focus(true);
    TEST_EXPECT(ctx, !fixture.controllers.eligibility_calls);
    const std::uint64_t unavailable = fixture.submit(ECommand::acquire_controller, SAcquireController{ { 2u }, 0u, 1u, 1u });
    fixture.step();
    TEST_EXPECT(ctx, (fixture.terminal(unavailable) == EServiceStatus::unavailable));
    SUse unassigned;
    if (!unassigned.acquire(fixture, EConnection::controller, false, {}, 1u, 1u, k_unassigned_device))
    {
        return;
    }
    unassigned.activate(fixture);
    TEST_EXPECT(ctx, !unassigned.reader.snapshot().device);
    const std::uint64_t request = fixture.submit(static_cast<std::uint16_t>(ECommand::acquire_catalogue), nullptr, 0u);
    fixture.step();
    const SPreparedServiceBorrow pending = fixture.prepared(request);
    TEST_EXPECT(ctx, pending.view.descriptor);
    if (!pending.view.descriptor) return;
    fixture.clock.time += UINT64_C(5000000001);
    //  Catalogue progress runs after this pump's completion flush; allow the
    //  retained terminal reply to be delivered by the following pump.
    for (unsigned step = 0u; (fixture.terminal(request) == EServiceStatus::unavailable) && (step < 4u); ++step)
    {
        fixture.step();
    }
    TEST_EXPECT(ctx, (fixture.terminal(request) == EServiceStatus::timed_out));
    const SControllerCatalogueV1& retained = *static_cast<const SControllerCatalogueV1*>(pending.view.descriptor);
    TEST_EXPECT(ctx, (retained.state->read(snapshot) == EStateRead::success));
    TEST_EXPECT(ctx, !fixture.router.provider_borrows_retired(fixture.provider));
    fixture.release(pending);
    fixture.router.release_borrow(fixture.client, { fixture.route, catalogue.borrow.borrow });
    fixture.step();
    TEST_EXPECT(ctx, (catalogue.view->state->read(snapshot) == EStateRead::success));
    fixture.router.quiesce_borrow(fixture.client, { fixture.route, catalogue.borrow.borrow });
    for (unsigned step = 0u; step < 8u; ++step) fixture.step();
}

#if MV_PLATFORM_WINDOWS
static void controller_native_acceptance(TTestContext& ctx, const bool interactive)
{
    SFixture fixture{ ctx, false, (interactive ? platform::native::window_adapter() : SNative::adapter()),
        platform::native::controller_adapter() };
    fixture.clock.native_time = true;
    SCatalogue catalogue;
    TEST_EXPECT(ctx, catalogue.acquire(fixture));
    if (!catalogue.view) return;
    SCatalogueSnapshot available;
    const ULONGLONG startup_deadline = GetTickCount64() + 5000u;
    do
    {
        fixture.step();
        TEST_EXPECT(ctx, (catalogue.view->state->read(available) == EStateRead::success));
        if (available.backend != EControllerBackend::initialising)
        {
            break;
        }
        Sleep(1u);
    } while (GetTickCount64() < startup_deadline);
    std::printf("GameInput backend=%u devices=%u error=0x%08x (zero devices is valid)\n",
        static_cast<unsigned>(available.backend), available.count, available.error);
    TEST_EXPECT(ctx, (available.backend == EControllerBackend::ready));
    if (available.backend != EControllerBackend::ready)
    {
        return;
    }
    //  Enumerate copied public results, including the revision check at the end.
    std::uint32_t cursor = 0u;
    bool enumeration_complete = false;
    for (std::uint32_t item = 0u; item <= k_device_capacity; ++item)
    {
        const std::uint64_t request = fixture.submit(ECommand::enumerate_device,
            SEnumerateDevice{ catalogue.borrow.borrow, available.revision, cursor });
        fixture.step();
        if (fixture.terminal(request) == EServiceStatus::stale)
        {
            break;
        }
        TEST_EXPECT(ctx, (fixture.terminal(request) == EServiceStatus::success));
        SDeviceResult device;
        bool found = false;
        for (std::uint32_t index = 0u; index < fixture.history_count; ++index)
        {
            const ServiceReply& reply = fixture.history[index].reply;
            if ((reply.request.value == request) && (reply.payload_size == sizeof(device)))
            {
                std::memcpy(&device, reply.payload, sizeof(device));
                found = true;
            }
        }
        TEST_EXPECT(ctx, (found && (device.revision == available.revision)));
        if (!found) return;
        if (device.flags & k_device_end)
        {
            enumeration_complete = true;
            break;
        }
        TEST_EXPECT(ctx, (device.device && (device.next_cursor > cursor) && (device.next_cursor <= k_device_capacity)));
        std::printf("  device=%llu eligible=%u claimed=%u\n", static_cast<unsigned long long>(device.device),
            ((device.flags & k_device_eligible) ? 1u : 0u), ((device.flags & k_device_claimed) ? 1u : 0u));
        cursor = device.next_cursor;
    }
    SCatalogueSnapshot after;
    TEST_EXPECT(ctx, (catalogue.view->state->read(after) == EStateRead::success));
    TEST_EXPECT(ctx, (enumeration_complete || (after.revision != available.revision)));
    if (after.revision != available.revision) std::printf("Catalogue changed during scan; repeat for a coherent list.\n");
    const CAssetId source = fixture.schema_source();
    fixture.source = tests::controller_schema();
    const std::uint64_t install = fixture.submit(ECommand::install_configuration, SInstallConfiguration{ source });
    for (unsigned step = 0u; !installation_token(fixture, install).value && (step < 20000u); ++step) fixture.step();
    const SInstallationToken installation = installation_token(fixture, install);
    TEST_EXPECT(ctx, installation.value);
    if (!installation.value) return;
    if (interactive) (void)fixture.window();
    SUse pipes[k_controller_capacity];
    for (std::uint32_t index = 0u; index < k_controller_capacity; ++index)
    {
        if (!pipes[index].acquire(fixture, EConnection::controller, false, installation, 8u, 4u + (index & 1u)))
        {
            return;
        }
        pipes[index].activate(fixture);
        controller_settle(fixture, pipes[index]);
        std::printf("  pipe=%u device=%llu context=%u\n", (index + 1u),
            static_cast<unsigned long long>(pipes[index].reader.snapshot().device), pipes[index].reader.snapshot().context);
    }
    if (!interactive)
    {
        std::printf("Runtime/pipe lifecycle smoke only; physical controls remain unverified.\n");
        return;
    }
    const HWND handle = reinterpret_cast<HWND>(SPlatformInputTestAccess::handle(*fixture.runtime));
    (void)SetForegroundWindow(handle);
    (void)SetFocus(handle);
    std::printf("120-second observation: 1-4 select displayed pipe; C changes its context; U unassigns it;\n"
        "R explicitly assigns available devices to unassigned pipes; Escape finishes. Move/release every control.\n"
        "After disconnect/reconnect, press R to reassign. Alt+Tab tests held-state recovery.\n"
        "Display refresh targets 60 Hz; periodic console logging remains once per second.\n");
    struct SDisplay
    {
        std::uint32_t buttons{}, records{};
        SVectorAction left, right;
        float left_trigger{}, right_trigger{};
        std::uint64_t time{}, domain{}, epoch{};
    } display[k_controller_capacity];
    constexpr int keys[]{ '1', '2', '3', '4', 'C', 'U', 'R', VK_ESCAPE };
    bool held[sizeof(keys) / sizeof(keys[0])]{};
    std::uint32_t selected = 0u;
    const ULONGLONG end = GetTickCount64() + 120000u;
    constexpr std::uint32_t k_display_hz = 60u;
    const std::chrono::steady_clock::duration display_interval =
        std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::seconds{ 1 }) / k_display_hz;
    std::chrono::steady_clock::time_point display_at = std::chrono::steady_clock::now();
    std::chrono::steady_clock::time_point log_at = display_at;
    while ((GetTickCount64() < end) && IsWindow(handle) && !fixture.runtime->cancelling())
    {
        fixture.step();
        for (std::uint32_t index = 0u; index < k_controller_capacity; ++index)
        {
            SUse& use = pipes[index];
            SDisplay& values = display[index];
            for (unsigned work = 0u; work < k_action_capacity; ++work)
            {
                SInputEvent event;
                const EInputRead read = use.reader.next(event);
                if (read == EInputRead::empty) break;
                if ((read == EInputRead::failed) || (read == EInputRead::closing))
                {
                    std::printf("Pipe %u reader stopped unexpectedly: %u\n", (index + 1u), static_cast<unsigned>(read));
                    TEST_EXPECT(ctx, false);
                    return;
                }
                if (read == EInputRead::cancelled)
                {
                    (void)use.reader.take_cancellation();
                    const std::uint32_t records = values.records;
                    values = {};
                    values.records = records;
                }
                if (read != EInputRead::record) continue;
                TEST_EXPECT(ctx, (use.reader.validate(event) == EInputValidation::current));
                ++values.records;
                values.time = event.action.time_ns;
                values.domain = event.clock_domain;
                values.epoch = event.clock_epoch;
                const std::uint32_t control = event.action.subject - 100u;
                if (control < 14u)
                {
                    SDigitalAction value;
                    std::memcpy(&value, event.action.payload, sizeof(value));
                    if (value.active) values.buttons |= 1u << control;
                    else values.buttons &= ~(1u << control);
                }
                else if (control == 14u) std::memcpy(&values.left, event.action.payload, sizeof(values.left));
                else if (control == 15u) std::memcpy(&values.right, event.action.payload, sizeof(values.right));
                else if (control == 16u) std::memcpy(&values.left_trigger, event.action.payload, sizeof(values.left_trigger));
                else if (control == 17u) std::memcpy(&values.right_trigger, event.action.payload, sizeof(values.right_trigger));
            }
            SBoundaryReady ready;
            if (use.reader.boundary_ready(ready)) use.acknowledge(fixture);
        }
        for (unsigned key = 0u; key < (sizeof(keys) / sizeof(keys[0])); ++key)
        {
            const bool down = (GetForegroundWindow() == handle) && ((GetAsyncKeyState(keys[key]) & 0x8000) != 0);
            const bool pressed = down && !held[key];
            held[key] = down;
            if (!pressed) continue;
            if (key < k_controller_capacity) selected = key;
            else if (keys[key] == VK_ESCAPE) return;
            else if (keys[key] == 'C')
            {
                const SInputSnapshot& snapshot = pipes[selected].reader.snapshot();
                const std::uint64_t request = fixture.submit(ECommand::select_context,
                    SSelectContext{ pipes[selected].view->connection, ((snapshot.context == 4u) ? 5u : 4u) });
                fixture.step();
                std::printf("Context request: status=%u\n", static_cast<unsigned>(fixture.terminal(request)));
            }
            else
            {
                for (std::uint32_t index = 0u; index < k_controller_capacity; ++index)
                {
                    const SInputSnapshot& snapshot = pipes[index].reader.snapshot();
                    if (((keys[key] == 'U') && (index != selected)) || ((keys[key] == 'R') && snapshot.device))
                    {
                        continue;
                    }
                    const std::uint64_t target = (keys[key] == 'U') ? k_unassigned_device : k_default_device;
                    const std::uint64_t request = fixture.submit(ECommand::assign_device,
                        SAssignDevice{ pipes[index].view->connection, target, snapshot.action_generation });
                    fixture.step();
                    std::printf("Assignment pipe=%u status=%u\n", (index + 1u), static_cast<unsigned>(fixture.terminal(request)));
                }
            }
        }
        const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
        const SInputSnapshot& snapshot = pipes[selected].reader.snapshot();
        const SDisplay& values = display[selected];
        if (now >= display_at)
        {
            wchar_t title[512]{};
            (void)std::swprintf(title, 512u,
                L"Pad %u device %llu state %u context %u | buttons %04x L %.2f %.2f R %.2f %.2f T %.2f %.2f | records %u/%u/%u/%u",
                (selected + 1u), static_cast<unsigned long long>(snapshot.device), static_cast<unsigned>(snapshot.controller_state), snapshot.context,
                values.buttons, values.left.x, values.left.y, values.right.x, values.right.y, values.left_trigger, values.right_trigger,
                display[0].records, display[1].records, display[2].records, display[3].records);
            (void)SetWindowTextW(handle, title);
            //  Retain the cadence through small scheduling delays; skip missed refreshes.
            display_at += display_interval;
            if (display_at <= now) display_at = now + display_interval;
        }
        if (now >= log_at)
        {
            std::printf("Pipe %u device=%llu time=%llu domain/epoch=%llu/%llu receipt=%llu records=%u\n", (selected + 1u),
                static_cast<unsigned long long>(snapshot.device), static_cast<unsigned long long>(values.time),
                static_cast<unsigned long long>(values.domain), static_cast<unsigned long long>(values.epoch),
                static_cast<unsigned long long>(snapshot.receipt_awake_ns), values.records);
            log_at = now + std::chrono::seconds{ 1 };
        }
        Sleep(1u);
    }
    std::printf("Physical behaviour requires operator review; record each model and transport separately.\n");
}

void desktop_native_bookkeeping(TTestContext& ctx, SFixture& fixture, SUse& desktop)
{
    using namespace platform::native;
    using namespace platform::runtime::input_control;
    platform::runtime::CPlatformRuntime& runtime = *fixture.runtime;
    SWindow probe;
    probe.runtime = &runtime;
    probe.handle = SPlatformInputTestAccess::handle(runtime);
    const HWND handle = reinterpret_cast<HWND>(probe.handle);
    struct SKeyboardRestore
    {
        BYTE saved[256]{};
        bool valid{};
        ~SKeyboardRestore() { if (valid) (void)SetKeyboardState(saved); }
    } restore;
    restore.valid = GetKeyboardState(restore.saved) != FALSE;
    TEST_EXPECT(ctx, restore.valid);
    if (!restore.valid) return;
    BYTE keyboard[256]{};
    keyboard[VK_RETURN] = 0x80u;
    TEST_EXPECT(ctx, SetKeyboardState(keyboard));
    desktop_baseline(probe);
    TEST_EXPECT(ctx, (!probe.desktop.known[k_enter] && !probe.desktop.known[k_keypad_enter]));
    keyboard[VK_RETURN] = 0u;
    TEST_EXPECT(ctx, SetKeyboardState(keyboard));
    desktop_baseline(probe);
    TEST_EXPECT(ctx, (probe.desktop.known[k_enter] && probe.desktop.known[k_keypad_enter] &&
        !probe.desktop.keys[k_enter] && !probe.desktop.keys[k_keypad_enter]));
    keyboard[VK_LCONTROL] = keyboard[VK_CONTROL] = keyboard[VK_RMENU] = keyboard[VK_MENU] = 0x80u;
    TEST_EXPECT(ctx, SetKeyboardState(keyboard));
    desktop_baseline(probe);
    TEST_EXPECT(ctx, (probe.desktop.altgr && !probe.desktop.known[k_left_ctrl] && !probe.desktop.known[k_either_ctrl]));
    probe.desktop.genuine_ctrl = true;
    desktop_baseline(probe);
    TEST_EXPECT(ctx, (probe.desktop.keys[k_left_ctrl] && probe.desktop.known[k_left_ctrl] &&
        probe.desktop.keys[k_either_ctrl] && probe.desktop.known[k_either_ctrl]));
    std::memset(keyboard, 0, sizeof(keyboard));
    TEST_EXPECT(ctx, SetKeyboardState(keyboard));
    const auto deliver = [&](const UINT kind, const WPARAM key, const LPARAM flags, const bool paired)
    {
        //  Keep timer/paint traffic outside the deliberately adjacent synthetic
        //  key sequence. Lifecycle callbacks still run and can invalidate it.
        MSG unrelated{};
        for (std::uint32_t step = 0u; (step < 64u) && PeekMessageW(&unrelated, nullptr, 0u, 0u, PM_REMOVE); ++step)
        {
            (void)TranslateMessage(&unrelated);
            (void)DispatchMessageW(&unrelated);
        }
        TEST_EXPECT(ctx, PostMessageW(handle, kind, key, flags));
        MSG preview{};
        TEST_EXPECT(ctx, PeekMessageW(&preview, handle, kind, kind, PM_NOREMOVE));
        //  PostMessage timestamps depend on scheduler granularity. Explicitly
        //  give this synthetic pair the same stamp as its retained prefix.
        if (paired && probe.desktop.ctrl_pending) probe.desktop.ctrl_time = preview.time;
        if (paired && probe.desktop.ctrl_release_pending) probe.desktop.ctrl_release_time = preview.time;
        MSG message{};
        const bool retrieved = desktop_next(probe, message);
        TEST_EXPECT(ctx, (retrieved && (message.hwnd == handle) && (message.message == kind) && (message.wParam == key)));
        if (retrieved) (void)desktop_message(probe, message.message, message.wParam, message.lParam);
    };
    constexpr LPARAM k_ctrl_down = (0x1du << 16u) | 1u;
    constexpr LPARAM k_alt_down = (0x38u << 16u) | (1u << 24u) | 1u;
    constexpr LPARAM k_released = static_cast<LPARAM>((1u << 30u) | (1u << 31u));
    probe.desktop.genuine_ctrl = false;
    probe.desktop.known[k_left_ctrl] = false;
    probe.desktop.keys[k_left_ctrl] = false;
    deliver(WM_KEYDOWN, VK_CONTROL, k_ctrl_down, false);
    deliver(WM_SYSKEYDOWN, VK_MENU, k_alt_down, true);
    TEST_EXPECT(ctx, (probe.desktop.altgr && !probe.desktop.known[k_left_ctrl] && !probe.desktop.known[k_either_ctrl]));
    for (const UINT family : { WM_KEYDOWN, WM_SYSKEYDOWN })
    {
        for (const bool ctrl_first : { false, true })
        {
            probe.desktop = {};
            desktop_baseline(probe);
            deliver(WM_KEYDOWN, VK_CONTROL, k_ctrl_down, false);
            deliver(WM_KEYUP, VK_F12, ((0x58u << 16u) | k_released | 1u), false);
            TEST_EXPECT(ctx, probe.desktop.genuine_ctrl);
            deliver(WM_KEYDOWN, VK_CONTROL, k_ctrl_down, false);
            deliver(family, VK_MENU, k_alt_down, true);
            TEST_EXPECT(ctx, (probe.desktop.altgr && probe.desktop.keys[k_left_ctrl] && probe.desktop.keys[k_either_ctrl]));
            if (ctrl_first)
            {
                deliver(WM_KEYUP, VK_CONTROL, (k_ctrl_down | k_released), false);
                TEST_EXPECT(ctx, (probe.desktop.altgr && !probe.desktop.keys[k_left_ctrl] && !probe.desktop.keys[k_either_ctrl]));
            }
            deliver((family == WM_KEYDOWN) ? WM_KEYUP : WM_SYSKEYUP, VK_MENU, (k_alt_down | k_released), false);
            deliver(WM_KEYUP, VK_CONTROL, (k_ctrl_down | k_released), true);
            TEST_EXPECT(ctx, (!probe.desktop.altgr && (probe.desktop.keys[k_left_ctrl] == !ctrl_first) &&
                (probe.desktop.keys[k_either_ctrl] == !ctrl_first)));
            if (!ctrl_first) deliver(WM_KEYUP, VK_CONTROL, (k_ctrl_down | k_released), false);
            TEST_EXPECT(ctx, (!probe.desktop.genuine_ctrl && !probe.desktop.keys[k_left_ctrl] && !probe.desktop.keys[k_either_ctrl]));
        }
    }
    //  Physical UK trace: Ctrl, Ctrl+RAlt, Ctrl-up, then native AltGr repeat
    //  pairs whose Ctrl prefix changes from first-down to bit-30 repeat.
    const auto settle = [&]()
    {
        for (std::uint32_t step = 0u; step < 32u; ++step) fixture.step();
    };
    probe.desktop = {};
    desktop_baseline(probe);
    settle();
    desktop.drain(fixture);
    deliver(WM_KEYDOWN, VK_CONTROL, k_ctrl_down, false);
    deliver(WM_KEYUP, VK_F12, ((0x58u << 16u) | k_released | 1u), false);
    deliver(WM_KEYDOWN, VK_MENU, (k_alt_down | (1u << 29u)), false);
    deliver(WM_SYSKEYUP, VK_CONTROL, (k_ctrl_down | k_released | (1u << 29u)), false);
    TEST_EXPECT(ctx, (!probe.desktop.genuine_ctrl && !probe.desktop.keys[k_left_ctrl] && probe.desktop.keys[k_right_alt]));
    settle();
    desktop.drain(fixture);
    constexpr std::uint16_t k_ctrl_mask = 1u << 2u;
    constexpr std::uint16_t k_right_alt_mask = 1u << 5u;
    constexpr std::uint16_t k_altgr_mask = 1u << 8u;
    std::uint32_t modifier_records = 0u;
    for (const bool repeat : { false, true, true })
    {
        deliver(WM_KEYDOWN, VK_CONTROL, (k_ctrl_down | (1u << 29u) | (repeat ? (1u << 30u) : 0u)), false);
        deliver(WM_KEYDOWN, VK_MENU, (k_alt_down | (1u << 29u) | (1u << 30u)), true);
        TEST_EXPECT(ctx, (probe.desktop.altgr && !probe.desktop.genuine_ctrl &&
            !probe.desktop.keys[k_left_ctrl] && !probe.desktop.keys[k_either_ctrl] && probe.desktop.keys[k_right_alt]));
        settle();
        for (std::uint32_t step = 0u; step < 128u; ++step)
        {
            SInputEvent event;
            const EInputRead result = desktop.reader.next(event);
            if (result == EInputRead::empty) break;
            if ((result != EInputRead::record) || (event.stream != k_actions) || (event.action.kind != EActionKind::modifiers))
            {
                continue;
            }
            SModifierInput value;
            std::memcpy(&value, event.action.payload, sizeof(value));
            ++modifier_records;
            TEST_EXPECT(ctx, ((value.state.modifiers == (k_right_alt_mask | k_altgr_mask)) &&
                (value.state.modifiers_known & k_ctrl_mask)));
        }
        if (!repeat) TEST_EXPECT(ctx, (modifier_records == 1u));
    }
    TEST_EXPECT(ctx, (modifier_records == 1u));
    //  An ordinary quiet point must not replace tracked modifier knowledge with
    //  the OS's synthetic Ctrl state. Only a required recovery baseline may do so.
    const SDesktop tracked = SPlatformInputTestAccess::desktop(runtime);
    keyboard[VK_CONTROL] = keyboard[VK_LCONTROL] = keyboard[VK_MENU] = keyboard[VK_RMENU] = 0x80u;
    TEST_EXPECT(ctx, SetKeyboardState(keyboard));
    settle();
    const SDesktop& current = SPlatformInputTestAccess::desktop(runtime);
    TEST_EXPECT(ctx, ((current.keys[k_left_ctrl] == tracked.keys[k_left_ctrl]) &&
        (current.known[k_left_ctrl] == tracked.known[k_left_ctrl]) && (current.keys[k_right_alt] == tracked.keys[k_right_alt]) &&
        (current.altgr == tracked.altgr)));
    TEST_EXPECT(ctx, desktop_message(probe, WM_MOUSEMOVE, 0u, MAKELPARAM(10, 10)));
    settle();
    bool pointer_seen = false;
    for (std::uint32_t step = 0u; step < 128u; ++step)
    {
        SInputEvent event;
        const EInputRead result = desktop.reader.next(event);
        if (result == EInputRead::empty) break;
        if ((result == EInputRead::record) && (event.stream == k_actions) && (event.action.kind == EActionKind::pointer))
        {
            SPointerInput value;
            std::memcpy(&value, event.action.payload, sizeof(value));
            pointer_seen = true;
            TEST_EXPECT(ctx, ((value.state.modifiers == (k_right_alt_mask | k_altgr_mask)) &&
                (value.state.modifiers_known == k_modifier_mask)));
        }
    }
    TEST_EXPECT(ctx, pointer_seen);
    std::memset(keyboard, 0, sizeof(keyboard));
    TEST_EXPECT(ctx, SetKeyboardState(keyboard));
    //  A genuine unpaired Ctrl re-press while AltGr remains held still counts.
    deliver(WM_KEYDOWN, VK_CONTROL, k_ctrl_down, false);
    deliver(WM_KEYUP, VK_F12, ((0x58u << 16u) | k_released | 1u), false);
    TEST_EXPECT(ctx, (probe.desktop.genuine_ctrl && probe.desktop.keys[k_left_ctrl] && probe.desktop.keys[k_either_ctrl]));
    deliver(WM_KEYUP, VK_CONTROL, (k_ctrl_down | k_released), false);
    deliver(WM_KEYUP, VK_MENU, (k_alt_down | k_released), false);
    deliver(WM_KEYUP, VK_CONTROL, (k_ctrl_down | k_released), true);
    TEST_EXPECT(ctx, (!probe.desktop.keys[k_left_ctrl] && !probe.desktop.keys[k_either_ctrl] && !probe.desktop.keys[k_right_alt]));
    settle();
    desktop.drain(fixture);
    probe.desktop.dead = probe.desktop.translation = true;
    probe.desktop.turn_char = false;
    TEST_EXPECT(ctx, desktop_message(probe, WM_UNICHAR, 0x1f600u, 1));
    TEST_EXPECT(ctx, (probe.desktop.dead && probe.desktop.translation && !probe.desktop.turn_char));
}

void desktop_interactive(SFixture& fixture, SUse& desktop, const CInputConnection& connection, const HWND handle)
{
    std::printf("Desktop input: 30 seconds. The window title shows text, pointer/wheel values, modifier/button masks and capture.\n"
        "Type with your layouts/dead keys/AltGr; Backspace edits the title. Hold the left button to capture, drag outside, release.\n"
        "Change focus or monitor to inspect cancellation/DPI. Text is transient and is not logged; review physical expectations manually.\n");
    std::fflush(stdout);
    wchar_t text[128]{};
    std::size_t length = 0u;
    SPointerInput pointer;
    SWheelInput wheel;
    std::uint32_t records = 0u;
    bool want_capture = false;
    std::uint64_t capture_request = 0u;
    ULONGLONG display_at = 0u;
    const ULONGLONG until = GetTickCount64() + 30000u;
    while ((GetTickCount64() < until) && !fixture.runtime->failed() && (connection.snapshot().phase != EPhase::closing))
    {
        fixture.step();
        for (std::uint32_t step = 0u; step < 128u; ++step)
        {
            SInputEvent event;
            const EInputRead result = desktop.reader.next(event);
            if (result == EInputRead::empty) break;
            if (result == EInputRead::cancelled)
            {
                const std::uint32_t cancelled = desktop.reader.take_cancellation();
                if (cancelled & k_text) { length = 0u; text[0] = 0; }
                if (cancelled & k_actions) want_capture = false;
            }
            if ((result != EInputRead::record) || (desktop.reader.validate(event) != EInputValidation::current))
            {
                continue;
            }
            ++records;
            if (event.stream == k_text)
            {
                wchar_t scalar[2]{};
                const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                    reinterpret_cast<const char*>(event.text.payload), event.text.byte_count, scalar, 2);
                if ((count > 0) && ((length + static_cast<std::size_t>(count)) < 128u))
                {
                    for (int index = 0; index < count; ++index) text[length++] = scalar[index];
                    text[length] = 0;
                }
            }
            else if ((event.action.kind == EActionKind::pulse) && (event.action.subject == 10u) && length)
            {
                const wchar_t last = text[--length];
                if ((last >= 0xdc00u) && (last <= 0xdfffu) && length) --length;
                text[length] = 0;
            }
            else if ((event.action.kind == EActionKind::pointer) || (event.action.kind == EActionKind::button))
            {
                std::memcpy(&pointer, event.action.payload, sizeof(pointer));
                if ((event.action.kind == EActionKind::button) &&
                    (event.action.subject == platform::runtime::input_control::k_first_mouse_button))
                {
                    want_capture = (pointer.state.buttons & 1u) != 0u;
                }
            }
            else if (event.action.kind == EActionKind::wheel) std::memcpy(&wheel, event.action.payload, sizeof(wheel));
            else if (event.action.kind == EActionKind::modifiers) std::memcpy(&pointer.state, event.action.payload, sizeof(pointer.state));
        }
        SBoundaryReady ready;
        if (desktop.reader.boundary_ready(ready)) desktop.acknowledge(fixture);
        if (capture_request && (fixture.terminal(capture_request) != EServiceStatus::unavailable))
        {
            if (fixture.terminal(capture_request) != EServiceStatus::success) want_capture = false;
            capture_request = 0u;
        }
        const SInputSnapshot& snapshot = connection.snapshot();
        if (!capture_request && want_capture && !snapshot.capture_grant && !snapshot.pending && !snapshot.ingress_pending)
        {
            capture_request = fixture.submit(ECommand::set_capture,
                SSetCapture{ desktop.view->connection, snapshot.transition, snapshot.action_generation });
        }
        else if (!capture_request && !want_capture && snapshot.capture_grant)
        {
            capture_request = fixture.submit(ECommand::release_capture,
                SReleaseCapture{ desktop.view->connection, snapshot.transition, snapshot.capture_grant });
        }
        if (GetTickCount64() >= display_at)
        {
            wchar_t title[512]{};
            (void)std::swprintf(title, 512u, L"Input [%ls] | xy %.1f,%.1f wheel %.2f,%.2f mods %03x/%03x buttons %02x/%02x capture %llu records %u",
                text, pointer.x, pointer.y, wheel.horizontal, wheel.vertical,
                static_cast<unsigned>(pointer.state.modifiers), static_cast<unsigned>(pointer.state.modifiers_known),
                static_cast<unsigned>(pointer.state.buttons), static_cast<unsigned>(pointer.state.buttons_known),
                static_cast<unsigned long long>(snapshot.capture_grant), records);
            (void)SetWindowTextW(handle, title);
            display_at = GetTickCount64() + 100u;
        }
        Sleep(1u);
    }
    (void)SetWindowTextW(handle, L"Desktop input acceptance complete");
    std::printf("Observed %u records. Physical layout, editing and capture results require operator review.\n", records);
}

void desktop_native_acceptance(TTestContext& ctx, const bool interactive)
{
    SFixture fixture{ ctx, false, platform::native::window_adapter() };
    const CAssetId source = fixture.schema_source();
    const auto replace = [&](const std::string& from, const std::string& to)
    {
        const std::size_t at = fixture.source.find(from);
        TEST_EXPECT(ctx, (at != std::string::npos));
        if (at != std::string::npos) fixture.source.replace(at, from.size(), to);
    };
    replace(R"("ActionDefinition":{"held")", R"("ActionDefinition":{"editing":{"declaration":{"id":10,"kind":"pulse"}},"held")");
    replace(R"("InputSourceDefinition":{"key")", R"("InputSourceDefinition":{"editing_key":{"declaration":{"id":12,"kind":"physical_key","control":"backspace","direction":"whole"}},"key")");
    replace(R"("BindingDefinition":{"key_binding")", R"("BindingDefinition":{"editing_binding":{"declaration":{"id":13,"profile":3,"context":4,"action":10,"source":12,"parameters":0,"activation":"start_press","allow_during_text":true,"native_repeat":true,"reserved":0}},"key_binding")");
    replace(R"("data":[{"context":4,"action":7})", R"("data":[{"context":4,"action":10},{"context":4,"action":7})");
    const std::uint64_t install = fixture.submit(ECommand::install_configuration, SInstallConfiguration{ source });
    for (std::uint32_t step = 0u; !installation_token(fixture, install).value && (step < 20000u); ++step) fixture.step();
    const SInstallationToken token = installation_token(fixture, install);
    TEST_EXPECT(ctx, token.value);
    SUse desktop;
    if (!desktop.acquire(fixture, EConnection::desktop, false, token, 3u, 4u))
    {
        return;
    }
    desktop.activate(fixture);
    const HWND handle = reinterpret_cast<HWND>(SPlatformInputTestAccess::handle(*fixture.runtime));
    (void)SetForegroundWindow(handle);
    (void)SetFocus(handle);
    CInputConnection& connection = *SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::desktop);
    const auto pump = [&]()
    {
        for (std::uint32_t step = 0u; step < 32u; ++step) fixture.step();
    };
    pump();
    desktop.drain(fixture);
    if (connection.snapshot().pending) desktop.acknowledge(fixture);
    pump();
    TEST_EXPECT(ctx, !connection.snapshot().ingress_pending);
    const std::uint64_t enabled = fixture.submit(ECommand::enable_text,
        STextTarget{ desktop.view->connection, connection.snapshot().transition, 7u });
    pump();
    TEST_EXPECT(ctx, (fixture.terminal(enabled) == EServiceStatus::success));
    desktop.drain(fixture);
    desktop.acknowledge(fixture);
    pump();
    TEST_EXPECT(ctx, !connection.snapshot().ingress_pending);
    if (interactive)
    {
        desktop_interactive(fixture, desktop, connection, handle);
        return;
    }
    //  Inject into this owned native window, then consume through the public
    //  reader. This is native-message evidence, not physical-device acceptance.
    TEST_EXPECT(ctx, PostMessageW(handle, WM_CHAR, L'a', 1));
    TEST_EXPECT(ctx, PostMessageW(handle, WM_KEYDOWN, VK_BACK, (0x0eu << 16u) | 1u));
    TEST_EXPECT(ctx, PostMessageW(handle, WM_KEYUP, VK_BACK, (0x0eu << 16u) | (1u << 30u) | (1u << 31u) | 1u));
    TEST_EXPECT(ctx, PostMessageW(handle, WM_CHAR, L'b', 1));
    pump();
    char ordering[16]{};
    std::uint32_t used = 0u;
    for (std::uint32_t iteration = 0u; iteration < 128u; ++iteration)
    {
        SInputEvent event;
        const EInputRead result = desktop.reader.next(event);
        if (result == EInputRead::empty) break;
        if (result != EInputRead::record) continue;
        TEST_EXPECT(ctx, (desktop.reader.validate(event) == EInputValidation::current));
        if ((event.stream == k_text) && (used < 15u)) ordering[used++] = static_cast<char>(event.text.payload[0]);
        else if ((event.action.kind == EActionKind::pulse) && (used < 15u)) ordering[used++] = '#';
    }
    TEST_EXPECT(ctx, (std::strcmp(ordering, "a#b") == 0));
    TEST_EXPECT(ctx, (SendMessageW(handle, WM_UNICHAR, UNICODE_NOCHAR, 0) == TRUE));
    TEST_EXPECT(ctx, PostMessageW(handle, WM_UNICHAR, 0x1f600u, 1));
    TEST_EXPECT(ctx, PostMessageW(handle, WM_UNICHAR, 0xd800u, 1));
    TEST_EXPECT(ctx, PostMessageW(handle, WM_UNICHAR, 0x110000u, 1));
    pump();
    std::uint32_t unicode_records = 0u;
    for (std::uint32_t iteration = 0u; iteration < 128u; ++iteration)
    {
        SInputEvent event;
        const EInputRead result = desktop.reader.next(event);
        if (result == EInputRead::empty) break;
        if ((result == EInputRead::record) && (event.stream == k_text))
        {
            ++unicode_records;
            constexpr unsigned char expected[]{ 0xf0u, 0x9fu, 0x98u, 0x80u };
            TEST_EXPECT(ctx, ((event.text.byte_count == sizeof(expected)) && !std::memcmp(event.text.payload, expected, sizeof(expected))));
        }
    }
    TEST_EXPECT(ctx, (unicode_records == 1u));
    TEST_EXPECT(ctx, PostMessageW(handle, WM_MOUSEMOVE, 0u, MAKELPARAM(-12, 24)));
    TEST_EXPECT(ctx, PostMessageW(handle, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(12, 24)));
    TEST_EXPECT(ctx, PostMessageW(handle, WM_LBUTTONUP, 0u, MAKELPARAM(12, 24)));
    TEST_EXPECT(ctx, PostMessageW(handle, WM_MOUSEWHEEL, MAKEWPARAM(0u, (WHEEL_DELTA >> 1u)), MAKELPARAM(12, 24)));
    pump();
    bool pointer = false, wheel = false;
    unsigned buttons = 0u;
    for (std::uint32_t iteration = 0u; iteration < 128u; ++iteration)
    {
        SInputEvent event;
        const EInputRead result = desktop.reader.next(event);
        if (result == EInputRead::empty) break;
        if ((result != EInputRead::record) || (event.stream != k_actions))
        {
            continue;
        }
        if (event.action.kind == EActionKind::pointer)
        {
            SPointerInput value;
            std::memcpy(&value, event.action.payload, sizeof(value));
            pointer = value.x < 0.0f;
        }
        if (event.action.kind == EActionKind::button) ++buttons;
        if (event.action.kind == EActionKind::wheel)
        {
            SWheelInput value;
            std::memcpy(&value, event.action.payload, sizeof(value));
            wheel = value.vertical == 0.5f;
        }
    }
    TEST_EXPECT(ctx, (pointer && wheel && (buttons == 2u)));
    desktop_native_bookkeeping(ctx, fixture, desktop);
    const std::uint64_t grant = fixture.submit(ECommand::set_capture,
        SSetCapture{ desktop.view->connection, connection.snapshot().transition, connection.snapshot().action_generation });
    pump();
    TEST_EXPECT(ctx, ((fixture.terminal(grant) == EServiceStatus::success) && (GetCapture() == handle)));
    const std::uint64_t text_generation = connection.snapshot().text_generation;
    TEST_EXPECT(ctx, ReleaseCapture());
    TEST_EXPECT(ctx, (!connection.snapshot().capture_grant && (connection.snapshot().capture_reason == ECaptureReason::lost) &&
        (connection.snapshot().text_generation == text_generation)));
}
#endif

#if MV_PLATFORM_LINUX
void isolated_capture(TTestContext& ctx, xcb_connection_t* const competitor, const std::uint16_t pointer)
{
    //  Only the authenticated nested-server harness opts into changing
    //  focus or taking ownership. Ordinary native probes stay passive.
    const char* const isolated = std::getenv("MORPHIC_TEST_ISOLATED_X11");
    if (!isolated) return;
    const char* const display = std::getenv("DISPLAY");
    const char* const pid = std::getenv("MORPHIC_TEST_SERVER_PID");
    const auto nested = [&](const int descriptor)
    {
        ucred peer{};
        socklen_t size = sizeof(peer);
        return display && !std::strcmp(isolated, display) && std::getenv("XAUTHORITY") && pid &&
            !getsockopt(descriptor, SOL_SOCKET, SO_PEERCRED, &peer, &size) && (size == sizeof(peer)) &&
            (peer.pid > 0) && (peer.pid == std::strtol(pid, nullptr, 10));
    };
    if (!nested(xcb_get_file_descriptor(competitor)))
    {
        TEST_EXPECT(ctx, false);
        return;
    }
    SFixture fixture{ ctx, true, platform::native::window_adapter() };
    const std::uint64_t token = fixture.window();
    if (!token) return;
    if (!nested(SPlatformInputTestAccess::descriptor(*fixture.runtime)))
    {
        TEST_EXPECT(ctx, false);
        return;
    }
    const xcb_window_t client = SPlatformInputTestAccess::client(*fixture.runtime);
    xcb_generic_error_t* const focus = xcb_request_check(competitor,
        xcb_set_input_focus_checked(competitor, XCB_INPUT_FOCUS_PARENT, client, XCB_CURRENT_TIME));
    TEST_EXPECT(ctx, !focus);
    std::free(focus);
    const auto wait = [&fixture](const auto& done)
    {
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        do
        {
            fixture.step();
            if (done()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        } while (std::chrono::steady_clock::now() < until);
        return false;
    };
    SUse desktop;
    if (!desktop.acquire(fixture, EConnection::desktop, false, {}, 1u, 1u, k_default_device, token))
    {
        return;
    }
    desktop.activate(fixture);
    CInputConnection& owner = *SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::desktop);
    const SInputSnapshot& state = owner.snapshot();
    TEST_EXPECT(ctx, wait([&]() { return !state.pending && !state.ingress_pending; }));
    const auto compete = [&]()
    {
        constexpr std::uint32_t mask = XCB_INPUT_XI_EVENT_MASK_MOTION;
        const auto cookie = xcb_input_xi_grab_device(competitor, client, XCB_CURRENT_TIME, XCB_NONE, pointer,
            XCB_GRAB_MODE_ASYNC, XCB_GRAB_MODE_ASYNC, false, 1u, &mask);
        auto* const reply = xcb_input_xi_grab_device_reply(competitor, cookie, nullptr);
        const int result = reply ? reply->status : -1;
        std::free(reply);
        return result;
    };
    const SSetCapture acquire{ desktop.view->connection, state.transition, state.action_generation };
    const auto request = [&](const ECommand command, const auto& payload, const EServiceStatus expected)
    {
        const std::uint64_t id = fixture.submit(command, payload);
        TEST_EXPECT(ctx, wait([&]() { return fixture.terminal(id) != EServiceStatus::unavailable; }));
        TEST_EXPECT(ctx, (fixture.terminal(id) == expected));
        return id;
    };
    const std::uint64_t grant = request(ECommand::set_capture, acquire, EServiceStatus::success);
    TEST_EXPECT(ctx, ((state.capture_grant == grant) && (compete() == XCB_GRAB_STATUS_ALREADY_GRABBED)));
    request(ECommand::release_capture, SReleaseCapture{ acquire.connection, acquire.transition, grant }, EServiceStatus::success);
    TEST_EXPECT(ctx, (!state.capture_grant && (compete() == XCB_GRAB_STATUS_SUCCESS)));
    request(ECommand::set_capture, acquire, EServiceStatus::native_failure);
    TEST_EXPECT(ctx, ((state.phase == EPhase::active) && !state.capture_grant));
    xcb_generic_error_t* const error = xcb_request_check(competitor,
        xcb_input_xi_ungrab_device_checked(competitor, XCB_CURRENT_TIME, pointer));
    TEST_EXPECT(ctx, !error);
    std::free(error);
    request(ECommand::set_capture, acquire, EServiceStatus::success);
    desktop.reader.close();
    fixture.release(desktop.borrow);
    TEST_EXPECT(ctx, wait([&]() { return !SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::desktop); }));
    TEST_EXPECT(ctx, (compete() == XCB_GRAB_STATUS_SUCCESS));
    xcb_input_xi_ungrab_device(competitor, XCB_CURRENT_TIME, pointer);
    xcb_flush(competitor);
}
#endif

void availability_desktop_discovery(TTestContext& ctx)
{
    using namespace platform::windows;
    for (unsigned schedule = 0u; schedule < 4u; ++schedule)
    {
        SFixture fixture{ ctx };
        fixture.other_window_route = fixture.open(fixture.other, k_window_contract);
        SUse controller;
        TEST_EXPECT(ctx, controller.acquire(fixture, EConnection::controller, true));
        controller.ready(fixture);
        std::uint64_t native_window{};
        if (schedule & 1u) native_window = fixture.window(true);
        const std::uint64_t acquisition = fixture.submit(static_cast<std::uint16_t>(EWindowCommand::acquire_availability), nullptr, 0u, false, true);
        fixture.step();
        const SPreparedServiceBorrow observer = fixture.prepared(acquisition);
        TEST_EXPECT(ctx, (observer.view.descriptor && (observer.view.size == sizeof(SWindowAvailabilityViewV1)) && (observer.view.version == 1u)));
        if (!observer.view.descriptor || (observer.view.size != sizeof(SWindowAvailabilityViewV1)) || (observer.view.version != 1u))
        {
            return;
        }
        const auto* const availability = static_cast<const SWindowAvailabilityViewV1*>(observer.view.descriptor);
        TEST_EXPECT(ctx, (availability->is_valid() && (availability->provider.value == fixture.provider.instance.value) &&
            (availability->consumer.value == fixture.client.instance.value)));
        if (!availability->is_valid()) return;
        SWindowAvailabilitySnapshot snapshot;
        TEST_EXPECT(ctx, ((availability->state->read(snapshot) == EWindowRead::success) &&
            (snapshot.state == (native_window ? EWindowAvailability::ready : EWindowAvailability::no_window))));
        const ServiceNotificationRegistered registration = fixture.registration(observer, false, true);
        const SWindowAvailabilityReady ready{ observer.borrow, registration.registration, { acquisition } };
        const std::uint64_t readiness = fixture.submit(static_cast<std::uint16_t>(EWindowCommand::availability_ready), &ready, sizeof(ready), false, true);
        fixture.step();
        TEST_EXPECT(ctx, ((fixture.terminal(acquisition) == EServiceStatus::success) && (fixture.terminal(readiness) == EServiceStatus::success)));
        if (!native_window) native_window = fixture.window(true);
        registration.reader.clear_pending();
        TEST_EXPECT(ctx, ((availability->state->read(snapshot) == EWindowRead::success) &&
            (snapshot.state == EWindowAvailability::ready) && (snapshot.window == native_window)));
        SPreparedServiceBorrow creator;
        for (std::uint32_t i = 0u; i < fixture.history_count; ++i)
        {
            const SReceived& received = fixture.history[i];
            if (received.second && (received.reply.notice == EServiceNotice::prepared) &&
                (received.reply.opcode == static_cast<std::uint16_t>(EWindowCommand::create_window)))
            {
                std::memcpy(&creator, received.reply.payload, sizeof(creator));
            }
        }
        TEST_EXPECT(ctx, creator.borrow.value);
        SUse desktop;
        //  The Executive uses the discovered exact identity directly on its input
        //  route. It never requests an acquire_window borrow.
        TEST_EXPECT(ctx, desktop.acquire(fixture, EConnection::desktop, false, {}, 1u, 1u, k_default_device, snapshot.window));
        desktop.ready(fixture);
        TEST_EXPECT(ctx, (desktop.view && (desktop.view->provider.value == snapshot.provider)));
        for (std::uint32_t i = 0u; i < fixture.history_count; ++i)
        {
            const SReceived& received = fixture.history[i];
            TEST_EXPECT(ctx, (received.second || (received.reply.route.value != fixture.window_route.value) ||
                ((received.reply.opcode != static_cast<std::uint16_t>(EWindowCommand::acquire_window)) &&
                 (received.reply.opcode != static_cast<std::uint16_t>(EWindowCommand::create_window)))));
        }
        const bool graphics_first = (schedule & 2u) != 0u;
        if (graphics_first)
        {
            fixture.release(creator, true, true);
            fixture.step();
            TEST_EXPECT(ctx, (!fixture.native.destroyed && (availability->state->read(snapshot) == EWindowRead::success) &&
                (snapshot.state == EWindowAvailability::closing)));
        }
        desktop.reader.close();
        desktop.view = nullptr;
        fixture.release(desktop.borrow);
        fixture.step();
        if (!graphics_first)
        {
            TEST_EXPECT(ctx, (!fixture.native.destroyed && (availability->state->read(snapshot) == EWindowRead::success) &&
                (snapshot.state == EWindowAvailability::ready)));
            fixture.release(creator, true, true);
        }
        for (unsigned turn = 0u; !fixture.native.destroyed && (turn < 40u); ++turn) fixture.step();
        TEST_EXPECT(ctx, ((fixture.native.destroyed == 1u) && (availability->state->read(snapshot) == EWindowRead::success) &&
            (snapshot.state == EWindowAvailability::no_window) && !snapshot.window));
        TEST_EXPECT(ctx, (SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::controller) != nullptr));
        controller.reader.close();
        controller.view = nullptr;
        fixture.release(controller.borrow, true);
        fixture.release(observer, false, true);
        fixture.step();
    }
}

}   //  namespace

void run_input_mapper_tests(tests::TTestContext& ctx);
void run_gameinput_ownership_tests(tests::TTestContext& ctx);

void run_platform_input_tests(tests::TTestContext& ctx)
{
    run_gameinput_ownership_tests(ctx);
    run_input_mapper_tests(ctx);
    mapper_runtime_integration(ctx);
    mapper_clock_batch(ctx);
    installation_lifecycle(ctx);
    installation_cancellation(ctx);
    installation_shutdown_retention(ctx);
    installation_admission_and_owner(ctx);
    installation_conditioning_failure(ctx);
    readiness_and_ordering(ctx);
    pressure_and_recovery(ctx);
    independent_streams_and_validation(ctx);
    deadlines_admission_and_retirement(ctx);
    copied_marker_and_bounded_snapshot(ctx);
    transition_serialisation(ctx);
    eligible_pause_cancel_and_replacement(ctx);
    concurrent_merge_and_recovery(ctx, false);
    concurrent_merge_and_recovery(ctx, true);
    notification_failure_and_closure(ctx);
    local_cancellation_survives_overflow(ctx);
#if MV_PLATFORM_LINUX
    x11_keyboard(ctx);
    x11_pointer_query(ctx);
    x11_pointer(ctx);
    x11_ordering(ctx);
#endif
    quiet_desktop_socket(ctx);
    deferred_desktop(ctx);
    native_freeze_focus_loss(ctx);
    capture_authority(ctx);
    desktop_early_return(ctx);
    deferred_capture(ctx);
    capture_failure_cleanup(ctx);
    controller_catalogue_and_claims(ctx);
    controller_source_history(ctx);
    controller_parallel_recovery(ctx);
    controller_eligibility_edges(ctx);
    controller_unavailable_and_catalogue_retirement(ctx);
#if MV_PLATFORM_LINUX
    evdev_startup(ctx);
    evdev_visibility(ctx);
    evdev_probe_access(ctx);
    evdev_probe_failures(ctx);
    evdev_scan_races(ctx);
    evdev_capacity(ctx);
    evdev_replacement(ctx);
    evdev_layouts(ctx);
    evdev_buttons(ctx, false);
    evdev_buttons(ctx, true);
    evdev_axes(ctx, false);
    evdev_axes(ctx, true);
    evdev_clock(ctx);
    evdev_ordinal(ctx);
    evdev_overrun(ctx);
    evdev_pending_replacement(ctx);
    evdev_first_press(ctx, false);
    evdev_first_press(ctx, true);
    evdev_known_holds(ctx);
    evdev_query_races(ctx);
    evdev_release_pulse(ctx);
    evdev_age(ctx);
    evdev_stalled(ctx);
    evdev_motion(ctx);
    evdev_second_drop(ctx);
    evdev_supersession(ctx);
    evdev_split_packets(ctx);
    evdev_pipe_transfer(ctx);
    evdev_read_slice(ctx);
    evdev_held_hotplug(ctx);
    evdev_cadence(ctx, false);
    evdev_cadence(ctx, true);
    evdev_cancel_continuation(ctx, false);
    evdev_cancel_continuation(ctx, true);
    for (const ERemoval removal : { ERemoval::held, ERemoval::readable_hangup, ERemoval::read_error,
        ERemoval::buffered, ERemoval::mapping, ERemoval::published, ERemoval::delivered })
    {
        evdev_removal(ctx, removal);
    }
    //  EV_SYN values are undefined. A terminating report with value 1
    //  must deliver the same early key-up as an ordinary report.
    evdev_removal(ctx, ERemoval::delivered, 1);
    evdev_pressure(ctx);
    evdev_stop_pending(ctx);
#endif
}

int run_platform_input_focused()
{
    tests::TTestContext ctx;
    run_platform_input_tests(ctx);
    return ctx.report("PlatformInput");
}

int run_platform_input_freeze_focused()
{
    tests::TTestContext ctx;
    native_freeze_focus_loss(ctx);
    return ctx.report("PlatformInputFreeze");
}

int run_platform_availability_input_focused()
{
    tests::TTestContext ctx;
    availability_desktop_discovery(ctx);
    return ctx.report("PlatformAvailabilityInput");
}

int run_platform_input_shutdown_focused()
{
    tests::TTestContext ctx;
    installation_shutdown_retention(ctx);
    return ctx.report("PlatformInputShutdown");
}

int run_platform_input_native(const bool interactive)
{
#if MV_PLATFORM_WINDOWS
    tests::TTestContext ctx;
    desktop_native_acceptance(ctx, interactive);
    return ctx.report(interactive ? "DesktopInputInteractive" : "DesktopInputNativeMessages");
#elif MV_PLATFORM_LINUX
    if (interactive) return 2;
    using namespace platform::native;
    tests::TTestContext ctx;
    xcb_connection_t* const connection = xcb_connect(nullptr, nullptr);
    if (xcb_connection_has_error(connection))
    {
        xcb_disconnect(connection);
        return 2;
    }
    SWindow window;
    window.x11.client = xcb_generate_id(connection);
    const xcb_window_t root = xcb_setup_roots_iterator(xcb_get_setup(connection)).data->root;
    window.x11.root = root;
    xcb_create_window(connection, 0u, window.x11.client, root, 0, 0, 16u, 16u, 0u,
        XCB_WINDOW_CLASS_INPUT_OUTPUT, XCB_COPY_FROM_PARENT, 0u, nullptr);
    SX11Input input;
    const xcb_window_t client = window.x11.client;
    const xcb_window_t unused = xcb_generate_id(connection);
    bool tested_capture{};
    for (const bool reject_selection : { false, true, false })
    {
        window.attachment = EDesktopAttachment::preparing;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while ((window.attachment == EDesktopAttachment::preparing) && (std::chrono::steady_clock::now() < deadline))
        {
            //  Force BadWindow on XISelectEvents alone, after pairing.
            if (reject_selection && (input.step == SX11Input::EStep::keyboard_info)) window.x11.client = unused;
            const bool advanced = input.advance(window, connection);
            window.x11.client = client;
            if (!advanced) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            xcb_flush(connection);
        }
        TEST_EXPECT(ctx, (window.attachment == EDesktopAttachment::complete));
        if (reject_selection)
        {
            TEST_EXPECT(ctx, ((window.desktop_status == services::EServiceStatus::native_failure) &&
                input.selected && !input.keymap && !input.keys.translation));
        }
        else
        {
            TEST_EXPECT(ctx, (input.selected && input.opcode && input.xkb_event && input.keymap && input.keys.translation));
        }
        if (input.keys.translation)
        {
            if (!tested_capture)
            {
                isolated_capture(ctx, connection, input.pointer);
                tested_capture = true;
            }
            unsigned requests[2]{};
            TEST_EXPECT(ctx, (input.begin_sample(connection, client, 7u, true, requests) == 2u));
            auto* const keys = xcb_query_keymap_reply(connection, { requests[0] }, nullptr);
            auto* const pointer = xcb_input_xi_query_pointer_reply(connection, { requests[1] }, nullptr);
            platform::runtime::SInputObservation observation;
            TEST_EXPECT(ctx, (keys && pointer && input.baseline(window, keys, pointer, observation)));
            TEST_EXPECT(ctx, (window.desktop.position_known && (observation.count >= 2u) && window.desktop.known[1u] &&
                window.desktop.known[platform::runtime::input_control::k_left_ctrl]));
            SFixture fixture{ ctx, true, SNative::desktop_adapter() };
            window.runtime = &*fixture.runtime;
            const bool held = window.desktop.keys[1u];
            TEST_EXPECT(ctx, (input.refresh_keyboard(window, connection) && (window.desktop.keys[1u] == held)));
            if (pointer && keys)
            {
                ++pointer->buttons_len;
                TEST_EXPECT(ctx, !input.baseline(window, keys, pointer, observation));
            }
            std::free(pointer);
            std::free(keys);
            TEST_EXPECT(ctx, (input.begin_sample(connection, client, 8u, false, requests) == 1u));
            auto* const fence = xcb_get_input_focus_reply(connection, { requests[0] }, nullptr);
            TEST_EXPECT(ctx, (fence && !input.sample.actions && input.sample.valid(8u)));
            std::free(fence);

            //  Feed removal evidence directly. The server pair itself stays
            //  intact, exercising reselection with reused IDs and stale events.
            SUse desktop;
            if (desktop.acquire(fixture, EConnection::desktop))
            {
                desktop.activate(fixture);
                for (unsigned turn = 0u; turn < 8u; ++turn) fixture.step();
                CInputConnection& owner = *SPlatformInputTestAccess::connection(*fixture.runtime, EConnection::desktop);
                const std::uint64_t generation = owner.snapshot().action_generation;
                SHierarchyPacket packet;
                packet.event.response_type = XCB_GE_GENERIC;
                packet.event.extension = input.opcode;
                packet.event.event_type = XCB_INPUT_HIERARCHY;
                packet.event.full_sequence = input.xi_selection;
                packet.event.num_infos = 1u;
                packet.event.length = sizeof(packet.device) >> 2u;
                packet.device.deviceid = input.pointer;
                packet.device.flags = XCB_INPUT_HIERARCHY_MASK_MASTER_REMOVED;
                TEST_EXPECT(ctx, input.event(window, &packet, connection));
                TEST_EXPECT(ctx, (input.recovering && !input.selected && !input.sample.epoch &&
                    (owner.snapshot().action_generation == (generation + 1u))));
                const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
                while ((window.attachment == EDesktopAttachment::preparing) && (std::chrono::steady_clock::now() < until))
                {
                    if (!input.advance(window, connection)) std::this_thread::sleep_for(std::chrono::milliseconds(1));
                    xcb_flush(connection);
                }
                TEST_EXPECT(ctx, (input.selected && !input.recovering && (window.desktop_status == EServiceStatus::success)));
                TEST_EXPECT(ctx, (input.event(window, &packet, connection) && !input.recovering &&
                    (owner.snapshot().action_generation == (generation + 1u))));
            }
            window.runtime = nullptr;
        }
        TEST_EXPECT(ctx, !xcb_connection_has_error(connection));
        window.attachment = EDesktopAttachment::retiring;
        TEST_EXPECT(ctx, input.advance(window, connection));
        TEST_EXPECT(ctx, (!input.selected && !input.keymap && !input.keys.translation && !input.pending));
    }
    xcb_disconnect(connection);
    return ctx.report("X11DesktopPreparation");
#else
    (void)interactive;
    return 2;
#endif
}

int run_platform_controller_native(const bool interactive)
{
#if MV_PLATFORM_WINDOWS
    tests::TTestContext ctx;
    controller_native_acceptance(ctx, interactive);
    return ctx.report(interactive ? "ControllerInputInteractive" : "ControllerInputNative");
#else
    (void)interactive;
    return 2;
#endif
}
