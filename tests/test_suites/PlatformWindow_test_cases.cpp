
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    PlatformWindow_test_cases.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    04 Nov 26
//
//  Tests window protocols and lifetimes through real Host routing with a simulated
//  native adapter, plus explicitly invoked Windows geometry and modal acceptance.

#include "framework/system/system_ids.hpp"
#include "tests/support/provider_endpoint_fixture.hpp"
#include "platform/runtime/platform_runtime.hpp"
#include "host/runtime/services/service_router.hpp"
#include "host/runtime/host_restrictions.hpp"
#include "host/runtime/host.hpp"
#include "framework/module/module_messages.hpp"
#include "tests/support/test_context.hpp"
#include "tests/support/test_allocator.hpp"
#include "tests/support/test_scopes.hpp"
#include "tests/environment/test_environment.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include "rendering/runtime/vulkan/device/vulkan_window.hpp"
#include "framework/platform/input_reader.hpp"
#include "tests/vulkan_audit/controlled.hpp"
#include "containers/TInstance.hpp"
#include <cstring>
#include <cstdio>
#include "platform/platform_defines.hpp"
#if MV_PLATFORM_WINDOWS
#include "platform/windows_include.hpp"
#include "platform/threading/thread_lifetime.hpp"
#include <vulkan/vulkan_win32.h>
#else
#include <cstdlib>
#include <thread>
#include <chrono>
#include <sys/socket.h>
#include <xcb/xcb.h>
#include <vulkan/vulkan_xcb.h>
#endif

namespace platform::runtime
{
struct SPlatformTestAccess
{
    static windows::CWindowPublication& window_publication(CPlatformRuntime& runtime) noexcept { return runtime.m_window.publication; }
    static const SWindowRecord& window(const CPlatformRuntime& runtime) noexcept { return runtime.m_window; }
    static bool seed_released_native_window(CPlatformRuntime& runtime) noexcept
    {
        runtime.m_window.token.value = 1u;
        const auto scope = runtime.enter_native(0u);
        if (!scope.value) return false;
        const auto status = runtime.m_adapter.create(runtime.m_window.native);
        runtime.leave_native(scope);
        return status == services::EServiceStatus::success;
    }
    static void native_first(CPlatformRuntime& runtime) noexcept { runtime.m_native_first = false; }
    static void exhaust_availability(CPlatformRuntime& runtime) noexcept
    {
        runtime.m_availability.revision = UINT64_MAX - 1u;
        runtime.m_availability.window = UINT64_MAX;
        runtime.availability_changed();
    }
    static std::uint32_t pending_commands(const CPlatformRuntime& runtime) noexcept { return runtime.m_command_count; }
    static std::uint32_t uses(const CPlatformRuntime& runtime) noexcept { return runtime.m_use_count; }
    static bool install_desktop(CPlatformRuntime& runtime) noexcept
    {
        const std::int32_t slot = runtime.m_input_installations.emplace();
        if (slot < 0) return false;
        SInputInstallation& installation = *runtime.m_input_installations.get_object(slot);
        installation.token.value = 1u;
        installation.kind = input::EConnection::desktop;
        installation.profile = 1u;
        if (!installation.contexts.resize(1u) || !installation.subjects.resize(1u))
        {
            return false;
        }
        installation.contexts[0] = installation.subjects[0] = 1u;
        return true;
    }
    static std::uint32_t observers(const CPlatformRuntime& runtime, const bool retiring = false) noexcept
    {
        std::uint32_t count{};
        for (const auto& use : runtime.m_availability_uses)
        {
            if (use && (!retiring || use->closing)) ++count;
        }
        return count;
    }
    static void permit_test_cleanup_retry(CPlatformRuntime& runtime) noexcept { runtime.m_window.destruction_failed = false; }
    static void discharge_fake_external_resources(CPlatformRuntime& runtime) noexcept
    {
        //  Test teardown explicitly destroys its simulated external dependency.
        //  This is not the production execution-ended path.
        for (auto slot = runtime.m_uses.first_live(); slot >= 0; slot = runtime.m_uses.next_live(slot))
        {
            auto& use = *runtime.m_uses.get_object(slot);
            if (use.quiescence == services::EServiceQuiescence::execution_ended)
            {
                use.quiescence = services::EServiceQuiescence::relinquished;
            }
        }
    }
};
}

namespace platform::windows
{
struct SWindowTestAccess
{
    static void seed(CWindowPublication& publication, const std::uint64_t sequence) noexcept
    {
        publication.m_revision.store(sequence);
    }
    static void retry(CWindowPublication& publication) noexcept { publication.m_revision.fetch_xor(1u); }
};

struct SWindowAvailabilityTestAccess
{
    static void exhaust(CWindowAvailabilityPublication& publication) noexcept
    {
        publication.m_sequence.store(0xfffffffcu);
    }
};
}

namespace
{

using tests::TTestContext;
using namespace services;
using namespace platform::windows;

//==============================================================================
//  Window test fixture and simulated native calls
//==============================================================================

struct SClock
{
    std::uint64_t time{ 100u };
    bool failed{ false }, realtime{ false };
    modules::CHostRestrictionPublication* changing{};
    static platform::threading::WaitError read(void* const context, std::uint64_t& value) noexcept
    {
        auto& clock = *static_cast<SClock*>(context);
        if (clock.realtime)
        {
            return platform::threading::query_awake_nanoseconds(value);
        }
        if (clock.changing)
        {
            modules::SHostRestrictionSnapshot sample;
            sample.generation = 1u;
            (void)clock.changing->publish(sample);
        }
        value = clock.time;
        return clock.failed ? platform::threading::WaitError{ platform::threading::EWaitError::native_failure, 1u } : platform::threading::WaitError{};
    }
    platform::threading::SAwakeClock source() noexcept { return { this, &read }; }
};

static void observe_extent(platform::runtime::CPlatformRuntime& runtime, const std::uint32_t width, const std::uint32_t height,
    const std::uint32_t dpi, const bool minimised) noexcept
{
    SWindowObservation value = runtime.observation();
    if (!minimised || (width && height))
    {
        value.pixel_width = width;
        value.pixel_height = height;
        value.extent_valid = 1u;
        value.dpi = dpi;
    }
    value.visibility = minimised ? EVisibility::minimised : EVisibility::shown;
    value.mode = EWindowMode::windowed;
    runtime.native_observation(value);
}

struct SNative
{
    unsigned created{ 0u }, destroyed{ 0u }, callbacks{ 0u }, dispatches{ 0u };
    std::uint32_t width{ 1920u }, height{ 1080u };
    SClock* clock{ nullptr };
    std::uint64_t dispatch_cost{ 0u };
    bool fail_create{ false }, fail_destroy{ false }, pending_close{ false }, pending_events{ false };
    bool native_loss_requested{ false }, initially_minimised{};
    bool delay{}, confirm{}, fail_dispatch{}, stop_during_dispatch{};
    std::uint64_t deadline{ UINT64_MAX }, remaining{};
    modules::CHostRestrictionPublication* retry_after_create{};
    modules::CHostRestrictionPublication* retry_after_dispatch{};
#if MV_PLATFORM_LINUX
    bool wrong_identity{}, stale_replacement{};
    const char* display{};
    xcb_connection_t* connection{};
    xcb_window_t client{};
    bool create_client(platform::native::SWindow& window)
    {
        int selected{};
        if (!connection) connection = xcb_connect(display, &selected);
        if (!connection || xcb_connection_has_error(connection))
        {
            return false;
        }
        // Keep the fixture connection and deliberately reuse the same retired XID.
        const xcb_screen_t& screen = *xcb_setup_roots_iterator(xcb_get_setup(connection)).data;
        if (!client) client = xcb_generate_id(connection);
        window.kind = ENativeWindow::x11;
        window.x11 = { display, static_cast<std::uint32_t>(std::strlen(display)), static_cast<unsigned>(selected),
            screen.root, client, screen.root_visual, { 1u, 2u, 3u, created } };
        constexpr char name[] = "_MORPHIC_WINDOW_ID";
        const auto cookie = xcb_intern_atom(connection, 0u, (sizeof(name) - 1u), name);
        xcb_intern_atom_reply_t* const atom = xcb_intern_atom_reply(connection, cookie, nullptr);
        if (!atom) return false;
        xcb_create_window(connection, XCB_COPY_FROM_PARENT, client, screen.root, 0, 0, 320u, 200u, 0u,
            XCB_WINDOW_CLASS_INPUT_OUTPUT, screen.root_visual, 0u, nullptr);
        const auto property = xcb_change_property_checked(connection, XCB_PROP_MODE_REPLACE, client,
            atom->atom, XCB_ATOM_CARDINAL, 32u, 4u, window.x11.identity);
        if (wrong_identity) ++window.x11.identity[3];
        if (stale_replacement && (created == 2u)) window.x11.identity[3] = 1u;
        std::free(atom);
        xcb_generic_error_t* const error = xcb_request_check(connection, property);
        if (!error) return true;
        std::free(error);
        return false;
    }
    ~SNative()
    {
        if (connection) xcb_disconnect(connection);
    }
#endif
    static inline SNative* current{ nullptr };
    static EServiceStatus create(platform::native::SWindow& window) noexcept
    {
        ++current->created;
        window.class_atom = 1u; // Partial ownership even without a handle.
        window.wake_at_ns = current->deadline;
#if MV_PLATFORM_LINUX
        window.wait_source = { platform::threading::EOwnerWaitSourceKind::readable_descriptor, 0, 0u };
#else
        window.wait_source.kind = platform::threading::EOwnerWaitSourceKind::owner_queue;
#endif
        if (current->delay)
        {
            if (current->pending_close) window.runtime->native_close();
            return EServiceStatus::success;
        }
#if MV_PLATFORM_LINUX
        if (current->display && !current->create_client(window))
        {
            return EServiceStatus::native_failure;
        }
#endif
        window.handle = 71u;
        window.instance = 72u;
        window.runtime->enter_native_callback();
        ++current->callbacks;
        observe_extent(*window.runtime, current->width, current->height, 144u, current->initially_minimised);
        if (current->pending_close)
        {
            window.runtime->native_close();
        }
        window.runtime->leave_native_callback();
        window.established = !current->fail_create;
        current->clock->changing = current->retry_after_create;
        return current->fail_create ? EServiceStatus::native_failure : EServiceStatus::success;
    }
    static bool dispatch(platform::native::SWindow& window, const std::uint64_t) noexcept
    {
        ++current->dispatches;
        current->remaining = window.remaining_ns;
        if (current->fail_dispatch)
        {
            window.domain = platform::native::EWindowDomain::connection;
            window.operation = platform::native::EWindowOperation::dispatch;
            window.error = 81u;
            return false;
        }
        if (!window.established && current->confirm)
        {
            window.handle = 71u;
            window.instance = 72u;
            observe_extent(*window.runtime, current->width, current->height, 96u, false);
            window.established = true;
            window.wake_at_ns = UINT64_MAX;
            current->clock->changing = current->retry_after_dispatch;
            if (current->stop_during_dispatch) window.runtime->native_stop();
        }
        window.work_pending = current->pending_events;
        if (current->clock)
        {
            current->clock->time += current->dispatch_cost;
        }
        return true;
    }
    static bool destroy(platform::native::SWindow& window) noexcept
    {
        if (current->fail_destroy) return false;
#if MV_PLATFORM_LINUX
        if (current->connection)
        {
            xcb_destroy_window(current->connection, current->client);
            xcb_flush(current->connection);
        }
#endif
        ++current->destroyed;
        window.runtime->enter_native_callback();
        ++current->callbacks;
        window.runtime->leave_native_callback();
        window.handle = window.instance = 0u;
        window.class_atom = 0u;
        return true;
    }
    static const platform::native::SWindowAdapter& adapter() noexcept
    {
        static const platform::native::SWindowAdapter value{ &create, &dispatch, &destroy };
        return value;
    }
};

struct SFixture
{
    TTestContext& tests;
    SClock clock;
    SNative native;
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
        if (self.transport_busy) return modules::ESubmission::busy;
        return tests::submit_common_pod(self.provider, message);
    }
    static inline const modules::SCommunicationV1 facade_functions{ &facade_post };
    modules::CCommunication communication{ facade_functions, this };
    modules::SExecutionContext context;
    TInstance<platform::runtime::CPlatformRuntime> runtime;
    SServiceRoute route, other_route;
    std::uint64_t sequence{ 0u }, other_sequence{ 0u };
    bool completion_busy{ false };
    std::uint32_t accepted_completions{};
    bool prepare_busy{ false };
    bool post_busy{ false };
    bool transport_busy{ false };
    threading::CErasedPodMsg posted[2];
    unsigned posted_count{ 0u };
    std::uint64_t binding_cost{ 0u };
    bool stop_when_binding{};
    std::atomic<unsigned> native_modes{ 0u }, cancel_requested{ 0u }, maintenance_calls{ 0u };
    modules::SExecutionProgress progress;
    bool callback_failed{ false }, expect_failure{ false };
    void invoke(const modules::SInvocation& invocation, modules::SExecutionProgress& result) noexcept
    {
        const modules::EExecutionStatus status = runtime->handle(invocation, result);
        if (status != modules::EExecutionStatus::success)
        {
            callback_failed = true;
            TEST_EXPECT(tests, (expect_failure && (status == modules::EExecutionStatus::failed)));
        }
    }

    static EServiceStatus MV_STD_ABI_CALL post(void* const context, const threading::CErasedPodMsg* const message) noexcept
    {
        auto& self = *static_cast<SFixture*>(context);
        if (self.post_busy || (self.posted_count == 2u))
        {
            return EServiceStatus::busy;
        }
        self.posted[self.posted_count++] = *message;
        return EServiceStatus::success;
    }

    static EServiceStatus MV_STD_ABI_CALL complete(void* const context, const ServiceReply* const reply) noexcept
    {
        auto& self = *static_cast<SFixture*>(context);
        if (self.completion_busy) return EServiceStatus::busy;
        const EServiceStatus status = self.router.complete(self.provider, *reply);
        if (status == EServiceStatus::success) ++self.accepted_completions;
        return status;
    }
    static EServiceStatus MV_STD_ABI_CALL commit(void* const context, const ServiceReply* const reply) noexcept
    {
        auto& self = *static_cast<SFixture*>(context);
        return self.completion_busy ? EServiceStatus::busy : self.router.commit_resource(self.provider, *reply);
    }
    static EServiceStatus MV_STD_ABI_CALL prepare(void* const context, const SServiceBorrowOffer* const offer,
        SServiceBorrow* const borrow) noexcept
    {
        auto& self = *static_cast<SFixture*>(context);
        return self.prepare_busy ? EServiceStatus::busy : self.router.prepare_borrow(self.provider, *offer, *borrow);
    }
    static EServiceStatus MV_STD_ABI_CALL begin(void* const context, const SServiceBorrow borrow) noexcept
    {
        auto& self = *static_cast<SFixture*>(context);
        return self.router.begin_borrow_retirement(self.provider, borrow);
    }
    static EServiceStatus MV_STD_ABI_CALL finish(void* const context, const SServiceBorrow borrow) noexcept
    {
        auto& self = *static_cast<SFixture*>(context);
        return self.router.finish_borrow_retirement(self.provider, borrow);
    }
    static EServiceStatus MV_STD_ABI_CALL bind(void* const context, const SServiceBorrow borrow,
        const SNotificationRegistration registration, threading::SNotificationEndpoint* const endpoint) noexcept
    {
        auto& self = *static_cast<SFixture*>(context);
        self.clock.time += self.binding_cost;
        if (self.stop_when_binding) self.runtime->native_stop();
        return self.router.bind_borrow_notification(self.provider, borrow, registration, *endpoint);
    }
    static modules::SRestrictionEnterResult MV_STD_ABI_CALL enter(void* const context, const modules::SRestrictionReason reason) noexcept
    {
        auto& self = *static_cast<SFixture*>(context);
        if ((reason.value == 3u) || (reason.value == 4u))
        {
            self.native_modes.fetch_add(1u);
        }
        return self.restrictions.enter(reason);
    }
    static modules::ERestrictionStatus MV_STD_ABI_CALL leave(void* const context, const modules::SRestrictionScope scope) noexcept
    { return static_cast<SFixture*>(context)->restrictions.leave(scope); }
    static modules::SHostMaintenanceResult MV_STD_ABI_CALL maintain(void* const context) noexcept
    {
        auto& self = *static_cast<SFixture*>(context);
        self.maintenance_calls.fetch_add(1u);
        modules::SHostMaintenanceResult result;
        result.status = modules::EMaintenanceStatus::success;
        result.cancel_native = result.shutdown_requested = self.cancel_requested.load();
        return result;
    }

    explicit SFixture(TTestContext& tests,
        const platform::native::SWindowAdapter& adapter = SNative::adapter()) noexcept : tests{ tests }
    {
        SNative::current = &native;
        native.clock = &clock;
        client.phase = other.phase = provider.phase = host::EClientPhase::ready;
        execution.restriction = restrictions.reader();
        context.instance = provider.instance;
        context.endpoint = provider.identity;
        context.communication = &communication;
        context.owner_wake = provider.owner_wake;
        execution.native_context = this;
        execution.enter_restriction = &enter;
        execution.leave_restriction = &leave;
        execution.maintain_host = &maintain;
        context.execution = &execution;
        TEST_EXPECT(tests, (runtime.emplace(context, adapter, clock.source()) && runtime->initialise()));
        const modules::SDeclaredService declaration{ k_window_contract, modules::EServiceDispatch::coordinator };
        host::SServiceProvider advertisement{ &provider, &declaration, 1u };
        for (auto* recipient : { &client, &other })
        {
            host::CRetainedReplies::CDispatch dispatch{ *recipient->pending_replies, 1u };
            TEST_EXPECT(tests, dispatch);
            TEST_EXPECT(tests, recipient->reserve_replies(1u));
            router.open({ module_ids::platform, 1u, 1u, { 1u } }, 1, *recipient, &advertisement);
            OpenServiceResult result;
            TEST_EXPECT(tests, (recipient->received(0).copy_payload_to(result) && (result.status == EServiceStatus::success)));
            ((recipient == &client) ? route : other_route) = result.route;
            recipient->discard(1u);
        }
    }

    std::uint64_t submit(const EWindowCommand opcode, const void* const payload = nullptr,
        const std::uint16_t size = 0u, const bool second = false) noexcept
    {
        auto& recipient = second ? other : client;
        ServiceRequest request;
        request.route = second ? other_route : route;
        request.request.value = ++(second ? other_sequence : sequence);
        request.opcode = static_cast<std::uint16_t>(opcode);
        request.payload_size = size;
        if (size)
        {
            std::memcpy(request.payload, payload, size);
        }
        TEST_EXPECT(tests, recipient.reserve_replies(2u));
        host::CRetainedReplies::CDispatch dispatch{ *recipient.pending_replies, 2u };
        TEST_EXPECT(tests, dispatch);
        router.request(request, static_cast<std::int32_t>(request.request.value), recipient);
        return request.request.value;
    }
    template<typename T> std::uint64_t submit(const EWindowCommand opcode, const T& request, const bool second = false) noexcept
    { return submit(opcode, &request, sizeof(request), second); }

    void progress_routes() noexcept
    {
        router.progress();
        for (host::SClientRecord* const recipient : { &client, &other, &provider })
        {
            tests::progress_service_outputs(router, *recipient);
        }
        router.progress();
    }

    void fault(const std::uint64_t generation) noexcept
    {
        modules::SInvocation invocation;
        invocation.time_budget_ns = 2000000u;
        invocation.wait_failure = { generation, { platform::threading::EOwnerWaitDomain::poll_events,
            platform::threading::EOwnerWaitOperation::poll_source, 17u } };
        TEST_EXPECT(tests, restrictions.begin_invocation(provider.instance, true));
        invoke(invocation, progress);
        TEST_EXPECT(tests, restrictions.end_invocation());
    }

    unsigned terminal_count(const std::uint64_t request) const noexcept
    {
        unsigned count{};
        for (std::uint32_t i = 0u; i < client.pending(); ++i)
        {
            ServiceReply reply;
            if (client.received(i).copy_payload_to(reply) && (reply.request.value == request) &&
                (reply.notice == EServiceNotice::completed)) ++count;
        }
        return count;
    }

    void step(const unsigned turns = 256u) noexcept
    {
        for (unsigned turn = 0u; turn < turns; ++turn)
        {
            progress_routes();
            (void)exchanges.progress(*this);
            TEST_EXPECT(tests, restrictions.begin_invocation(provider.instance, true));
            modules::SExecutionProgress result;
            modules::SInvocation invocation;
            invocation.time_budget_ns = 2000000u;
            threading::CErasedPodMsg incoming;
            for (std::uint32_t count = 0u; (count < 64u) && provider.channel->read_preamble_pod(incoming); ++count)
            {
                invocation.event = modules::EExecutionEvent::message;
                invocation.message = &incoming;
                invoke(invocation, result);
            }
            invocation.event = modules::EExecutionEvent::service_async;
            invocation.message = nullptr;
            invoke(invocation, result);
            progress = result;
            TEST_EXPECT(tests, restrictions.end_invocation());
            const bool work = exchanges.progress(*this);
            progress_routes();
            if (!work && !provider.channel->to_module.readable_count())
            {
                break;
            }
        }
    }

    SPreparedServiceBorrow prepared(const std::uint64_t request, const bool second = false) const noexcept
    {
        const auto& recipient = second ? other : client;
        for (std::uint32_t index = 0u; index < recipient.pending(); ++index)
        {
            ServiceReply reply;
            if (recipient.received(index).copy_payload_to(reply) && (reply.request.value == request) && (reply.notice == EServiceNotice::prepared))
            {
                SPreparedServiceBorrow result;
                std::memcpy(&result, reply.payload, sizeof(result));
                return result;
            }
        }
        return {};
    }
    EServiceStatus terminal(const std::uint64_t request, const bool second = false) const noexcept
    {
        const auto& recipient = second ? other : client;
        for (std::uint32_t index = 0u; index < recipient.pending(); ++index)
        {
            ServiceReply reply;
            if (recipient.received(index).copy_payload_to(reply) && (reply.request.value == request) && (reply.notice == EServiceNotice::completed))
            {
                return reply.status;
            }
        }
        return EServiceStatus::unavailable;
    }
    ServiceNotificationRegistered registration(const SPreparedServiceBorrow& borrow, const bool second = false) noexcept
    {
        auto& recipient = second ? other : client;
        TEST_EXPECT(tests, recipient.reserve_replies(1u));
        host::CRetainedReplies::CDispatch dispatch{ *recipient.pending_replies, 1u };
        TEST_EXPECT(tests, dispatch);
        router.register_notification(recipient, { (second ? other_route : route), borrow.borrow }, 400);
        ServiceNotificationRegistered result;
        TEST_EXPECT(tests, recipient.received(recipient.pending() - 1u).copy_payload_to(result));
        return result;
    }
    void ready(const std::uint64_t acquisition, const bool second = false) noexcept
    {
        const auto borrow = prepared(acquisition, second);
        TEST_EXPECT(tests, (borrow.view.descriptor != nullptr));
        if (!borrow.view.descriptor) return;
        const auto& view = *static_cast<const SWindowViewV1*>(borrow.view.descriptor);
        const auto registered = registration(borrow, second);
        TEST_EXPECT(tests, (registered.status == EServiceStatus::success));
        (void)submit(EWindowCommand::window_ready, SWindowReady{ view.window, borrow.borrow, registered.registration }, second);
    }
    void release(const SPreparedServiceBorrow& borrow, const bool second = false) noexcept
    {
        auto& recipient = second ? other : client;
        const auto source = second ? other_route : route;
        router.release_borrow(recipient, { source, borrow.borrow });
        router.quiesce_borrow(recipient, { source, borrow.borrow });
    }
    ~SFixture() noexcept
    {
        completion_busy = false;
        prepare_busy = false;
        transport_busy = false;
        for (auto* recipient : { &client, &other })
        {
            for (std::uint32_t index = 0u; index < recipient->pending(); ++index)
            {
                ServiceReply reply;
                if (recipient->received(index).copy_payload_to(reply) && (reply.notice == EServiceNotice::prepared))
                {
                    SPreparedServiceBorrow borrow;
                    std::memcpy(&borrow, reply.payload, sizeof(borrow));
                    release(borrow, (recipient == &other));
                }
            }
        }
        platform::runtime::SPlatformTestAccess::discharge_fake_external_resources(*runtime);
        TEST_EXPECT(tests, restrictions.begin_invocation(provider.instance, true));
        router.close_provider_admission(provider);
        modules::SExecutionProgress stopped;
        modules::SInvocation stop;
        stop.event = modules::EExecutionEvent::stop;
        invoke(stop, stopped);
        TEST_EXPECT(tests, restrictions.end_invocation());
        for (unsigned iteration = 0u; (iteration < 40u) && !runtime->stopped(); ++iteration)
        {
            client.discard(client.pending());
            other.discard(other.pending());
            step();
        }
        TEST_EXPECT(tests, (runtime->stopped() && router.provider_borrows_retired(provider)));
        TEST_EXPECT(tests, (callback_failed == expect_failure));
    }
};

//==============================================================================
//  Device input and rendering session probes
//==============================================================================

struct SDeviceInputProbe
{
    SFixture& fixture;
    SServiceRoute route;
    SPreparedServiceBorrow borrow;
    const platform::input::SInputEndpointV4* view{};
    platform::input::CInputReader reader;

    template<typename T> std::uint64_t submit(const platform::input::ECommand command, const T& payload)
    {
        ServiceRequest request;
        request.route = route;
        request.request.value = ++fixture.sequence;
        request.opcode = static_cast<std::uint16_t>(command);
        request.payload_size = sizeof(payload);
        std::memcpy(request.payload, &payload, sizeof(payload));
        TEST_EXPECT(fixture.tests, fixture.client.reserve_replies(2u));
        host::CRetainedReplies::CDispatch dispatch{ *fixture.client.pending_replies, 2u };
        TEST_EXPECT(fixture.tests, dispatch);
        fixture.router.request(request, static_cast<std::int32_t>(request.request.value), fixture.client);
        return request.request.value;
    }
    void acquire(const std::uint64_t window)
    {
        TEST_EXPECT(fixture.tests, platform::runtime::SPlatformTestAccess::install_desktop(*fixture.runtime));
        const modules::SDeclaredService declaration{ platform::input::k_input_contract, modules::EServiceDispatch::coordinator };
        host::SServiceProvider advertisement{ &fixture.provider, &declaration, 1u };
        TEST_EXPECT(fixture.tests, fixture.client.reserve_replies(1u));
        {
            host::CRetainedReplies::CDispatch dispatch{ *fixture.client.pending_replies, 1u };
            TEST_EXPECT(fixture.tests, dispatch);
            fixture.router.open({ module_ids::platform, declaration.contract.number, declaration.contract.version,
                { ++fixture.sequence } }, 401, fixture.client, &advertisement);
        }
        OpenServiceResult opened;
        TEST_EXPECT(fixture.tests, (fixture.client.received(fixture.client.pending() - 1u).copy_payload_to(opened) &&
            (opened.status == EServiceStatus::success)));
        route = opened.route;
        const std::uint64_t acquired = submit(platform::input::ECommand::acquire_desktop,
            platform::input::SAcquireDesktop{ { window }, { 1u }, 1u, 1u });
        fixture.step();
        borrow = fixture.prepared(acquired);
        TEST_EXPECT(fixture.tests, (borrow.view.descriptor && (borrow.view.size == sizeof(platform::input::SInputEndpointV4)) &&
            (borrow.view.version == 4u)));
        if (!borrow.view.descriptor) return;
        view = static_cast<const platform::input::SInputEndpointV4*>(borrow.view.descriptor);
        TEST_EXPECT(fixture.tests, (view->is_valid() && (view->window.value == window) &&
            (view->provider.value == fixture.provider.instance.value) && (view->consumer.value == fixture.client.instance.value)));
        TEST_EXPECT(fixture.tests, reader.install(*view, fixture.client.instance));
        TEST_EXPECT(fixture.tests, fixture.client.reserve_replies(1u));
        {
            host::CRetainedReplies::CDispatch dispatch{ *fixture.client.pending_replies, 1u };
            TEST_EXPECT(fixture.tests, dispatch);
            fixture.router.register_notification(fixture.client, { route, borrow.borrow }, 402);
        }
        ServiceNotificationRegistered registered;
        TEST_EXPECT(fixture.tests, (fixture.client.received(fixture.client.pending() - 1u).copy_payload_to(registered) &&
            (registered.status == EServiceStatus::success)));
        const std::uint64_t ready = submit(platform::input::ECommand::input_ready,
            platform::input::SInputReady{ view->connection, registered.registration, { acquired } });
        fixture.step();
        platform::input::SBoundaryReady boundary;
        for (unsigned turn = 0u; !reader.boundary_ready(boundary) && (turn < 512u); ++turn)
        {
            platform::input::SInputEvent event;
            const platform::input::EInputRead read = reader.next(event, 4u);
            if (read == platform::input::EInputRead::cancelled) (void)reader.take_cancellation();
            fixture.step();
        }
        TEST_EXPECT(fixture.tests, reader.boundary_ready(boundary));
        (void)submit(platform::input::ECommand::boundary_ready, boundary);
        TEST_EXPECT(fixture.tests, reader.submitted(boundary));
        fixture.step();
        TEST_EXPECT(fixture.tests, ((fixture.terminal(acquired) == EServiceStatus::success) &&
            (fixture.terminal(ready) == EServiceStatus::success)));
    }
    void release()
    {
        reader.close();
        view = nullptr;
        if (!borrow.borrow.value) return;
        fixture.router.release_borrow(fixture.client, { route, borrow.borrow });
        fixture.router.quiesce_borrow(fixture.client, { route, borrow.borrow });
        borrow = {};
    }
    ~SDeviceInputProbe() { release(); }
};

struct SRenderingSessionProbe
{
    SFixture& fixture;
    SDeviceInputProbe input{ fixture };
    rendering::CPlatformDependency dependency;
    rendering::vulkan::CWindowSession window;
    modules::SImplementationIdentity identity;
    std::int32_t dependency_slot{ -1 };
    unsigned surfaces{}, destroyed_surfaces{}, scenario{};
#if MV_PLATFORM_LINUX
    xcb_connection_t* private_connection{};
#endif
    const SWindowAvailabilityViewV1* observer{};
    bool fail_surface{}, transport_busy{}, deferred{};
    static inline SRenderingSessionProbe* active{};

    explicit SRenderingSessionProbe(SFixture& fixture) noexcept : fixture{ fixture }
    {
        active = this;
#if MV_PLATFORM_LINUX
        fixture.native.display = std::getenv("MORPHIC_TEST_XCB_DISPLAY");
#endif
        identity.role = mount_point_ids::platform;
    }
    static modules::ESubmission MV_STD_ABI_CALL post(void* const cookie, const modules::SDestination& destination,
        const threading::CErasedPodMsg& message) noexcept
    {
        SRenderingSessionProbe& self = *static_cast<SRenderingSessionProbe*>(cookie);
        if (destination.kind != modules::SDestination::EKind::host)
        {
            return modules::ESubmission::invalid;
        }
        if (self.transport_busy)
        {
            return modules::ESubmission::busy;
        }
        return tests::submit_common_pod(self.fixture.other, message);
    }
    static modules::ESubmission MV_STD_ABI_CALL post_owner(void* const cookie, const modules::SDestination&,
        threading::CErasedOwnerMsg&& message) noexcept
    {
        SRenderingSessionProbe& self = *static_cast<SRenderingSessionProbe*>(cookie);
        if (!message.is_message_a<modules::AcquireModuleDependencyRequest>())
        {
            return modules::ESubmission::invalid;
        }
        if (self.transport_busy)
        {
            return modules::ESubmission::busy;
        }
        self.dependency_slot = message.query_async_slot();
        message = {};
        return modules::ESubmission::accepted;
    }
    static inline const modules::SCommunicationV1 functions{ &post, &post_owner };
    modules::CCommunication communication{ functions, this };

    void step(rendering::vulkan::COwnerPeer* const device_owner = nullptr, rendering::CPlatformDependency* const device_dependency = nullptr)
    {
        rendering::CPlatformDependency& target_dependency = device_dependency ? *device_dependency : dependency;
        if (dependency_slot >= 0)
        {
            modules::ModuleResult result;
            result.action = modules::EModuleAction::acquire;
            result.notice = modules::EModuleNotice::completed;
            result.status = modules::EModuleStatus::success;
            result.instance = fixture.provider.instance;
            result.module = module_ids::platform;
            result.available = 1u;
            result.dependency = 61u;
            result.identity = &identity;
            TEST_EXPECT(fixture.tests, target_dependency.consume(threading::make_pod_message(dependency_slot, result)));
            dependency_slot = -1;
        }
        threading::CErasedPodMsg pod;
        while (fixture.other.read(pod))
        {
            OpenServiceRequest open;
            CloseServiceRequest close;
            ServiceRequest request;
            RegisterServiceNotification registration;
            ReleaseServiceBorrow release;
            CancelServiceRequest cancel;
            ServiceBorrowQuiescent quiescent;
            const std::uint32_t credits = pod.is_payload_a<ServiceRequest>() ? 2u :
                ((pod.is_payload_a<OpenServiceRequest>() || pod.is_payload_a<CloseServiceRequest>() ||
                    pod.is_payload_a<RegisterServiceNotification>()) ? 1u : 0u);
            TEST_EXPECT(fixture.tests, fixture.other.reserve_replies(credits));
            host::CRetainedReplies::CDispatch dispatch{ *fixture.other.pending_replies, credits };
            TEST_EXPECT(fixture.tests, dispatch);
            if (pod.copy_payload_to(open))
            {
                const modules::SDeclaredService declaration{ k_window_contract, modules::EServiceDispatch::coordinator };
                const host::SServiceProvider provider{ &fixture.provider, &declaration, 1u };
                fixture.router.open(open, pod.query_async_slot(), fixture.other, &provider);
            }
            else if (pod.copy_payload_to(close)) fixture.router.close(close, pod.query_async_slot(), fixture.other);
            else if (pod.copy_payload_to(request)) fixture.router.request(request, pod.query_async_slot(), fixture.other);
            else if (pod.copy_payload_to(registration)) fixture.router.register_notification(fixture.other, registration, pod.query_async_slot());
            else if (pod.copy_payload_to(release))
            {
                TEST_EXPECT(fixture.tests, !(device_owner ? audit_tests::native_window_pending(*device_owner) : window.native_pending()));
                fixture.router.release_borrow(fixture.other, release);
            }
            else if (pod.copy_payload_to(cancel)) fixture.router.cancel_request(fixture.other, cancel);
            else if (pod.copy_payload_to(quiescent))
            {
                TEST_EXPECT(fixture.tests, !(device_owner ? audit_tests::native_window_pending(*device_owner) : window.native_pending()));
                fixture.router.quiesce_borrow(fixture.other, quiescent);
            }
            else TEST_EXPECT(fixture.tests, false);
            fixture.other.accounted_pod();
        }
        fixture.step();
#if MV_PLATFORM_LINUX
        if (fixture.native.connection && (surfaces < fixture.native.created))
        {
            std::this_thread::sleep_for(std::chrono::milliseconds{ 1 });
        }
#endif
        while (fixture.other.pending())
        {
            const threading::CErasedPodMsg message = fixture.other.received(0u);
            fixture.other.discard(1u);
            if (device_owner)
            {
                bool handled{};
                TEST_EXPECT(fixture.tests, (device_owner->host(message, handled) && handled));
            }
            else TEST_EXPECT(fixture.tests, (window.owns(message) && window.host(message)));
        }
        if (!device_owner)
        {
            bool continuation{};
            TEST_EXPECT(fixture.tests, window.progress(communication, dependency, continuation));
            TEST_EXPECT(fixture.tests, dependency.progress(communication));
        }
    }
    static void device_step(void* const cookie, rendering::vulkan::COwnerPeer& owner, rendering::CPlatformDependency& dependency)
    {
        const tests::TMemoryContextScope scope{ test_environment::executable_memory_context() };
        static_cast<SRenderingSessionProbe*>(cookie)->step(&owner, &dependency);
    }
    static void device_change(void* const cookie, const unsigned action)
    {
        SRenderingSessionProbe& probe = *static_cast<SRenderingSessionProbe*>(cookie);
        SFixture& fixture = probe.fixture;
#if MV_PLATFORM_LINUX
        if (action == 14u)
        {
            TEST_EXPECT(fixture.tests, probe.private_connection &&
                !shutdown(xcb_get_file_descriptor(probe.private_connection), SHUT_RDWR));
            return;
        }
#endif
        if ((action == 8u) || (action == 9u))
        {
            SWindowTestAccess::retry(platform::runtime::SPlatformTestAccess::window_publication(*fixture.runtime));
            return;
        }
        if ((action == 1u) || (action == 4u))
        {
            SWindowAvailabilitySnapshot snapshot;
            TEST_EXPECT(fixture.tests, (probe.observer &&
                (probe.observer->state->read(snapshot) == EWindowRead::success) &&
                (snapshot.state == EWindowAvailability::ready) && snapshot.window &&
                (snapshot.provider == fixture.provider.instance.value) && !fixture.native.destroyed));
            if (action == 4u)
            {
                probe.input.acquire(snapshot.window);
                return;
            }
            if (probe.input.view)
            {
                platform::input::SInputSnapshot input;
                TEST_EXPECT(fixture.tests, ((probe.input.view->state->read(input) == platform::input::EStateRead::success) &&
                    (input.phase == platform::input::EPhase::active) && (probe.input.view->window.value == snapshot.window)));
            }
        }
        if ((action == 5u) || (action == 6u))
        {
            if (action == 5u)
            {
                platform::input::SInputSnapshot input;
                TEST_EXPECT(fixture.tests, (probe.input.view && !fixture.native.destroyed && probe.destroyed_surfaces &&
                    (probe.input.view->state->read(input) == platform::input::EStateRead::success) &&
                    (input.phase == platform::input::EPhase::closing)));
            }
            probe.input.release();
            return;
        }
        if (action == 15u)
        {
            TEST_EXPECT(fixture.tests, (probe.surfaces && !probe.destroyed_surfaces && !fixture.native.destroyed));
#if MV_PLATFORM_LINUX
            TEST_EXPECT(fixture.tests, (probe.private_connection && !xcb_connection_has_error(probe.private_connection)));
            if (probe.private_connection)
            {
                const xcb_get_geometry_cookie_t request = xcb_get_geometry(probe.private_connection, fixture.native.client);
                xcb_get_geometry_reply_t* const reply = xcb_get_geometry_reply(probe.private_connection, request, nullptr);
                TEST_EXPECT(fixture.tests, (reply && reply->width && reply->height));
                std::free(reply);
            }
#endif
            return;
        }
        if (action == 7u)
        {
            SWindowAvailabilitySnapshot snapshot;
            TEST_EXPECT(fixture.tests, ((fixture.native.destroyed == 1u) && probe.observer &&
                (probe.observer->state->read(snapshot) == EWindowRead::success) && !snapshot.window &&
                (snapshot.state == EWindowAvailability::no_window)));
            fixture.native.width = 1024u;
            fixture.native.height = 576u;
            return;
        }
        if (action == 0u) observe_extent(*fixture.runtime, 1280u, 720u, 96u, false);
        else if (action == 1u) observe_extent(*fixture.runtime, 0u, 0u, 96u, true);
        else if (action == 2u) fixture.runtime->native_close();
        else if ((action == 10u) || (action == 11u))
        {
            SWindowSnapshot snapshot;
            TEST_EXPECT(fixture.tests, (platform::runtime::SPlatformTestAccess::window_publication(*fixture.runtime).read(snapshot) == EWindowRead::success));
            if (action == 10u)
            {
                observe_extent(*fixture.runtime, snapshot.pixel_width, snapshot.pixel_height,
                    ((snapshot.dpi == 144u) ? 96u : 144u), false);
                const std::uint64_t before = snapshot.presentation_revision;
                TEST_EXPECT(fixture.tests, (platform::runtime::SPlatformTestAccess::window_publication(*fixture.runtime).read(snapshot) ==
                    EWindowRead::success));
                TEST_EXPECT(fixture.tests, (before == snapshot.presentation_revision));
            }
            else
            {
                fixture.runtime->invalidate_presentation();
            }
        }
        else if (action == 12u) observe_extent(*fixture.runtime, 1600u, 900u, 96u, false);
        else if (action == 13u) observe_extent(*fixture.runtime, 1920u, 1080u, 144u, false);
        else
        {
            fixture.router.close_provider_admission(fixture.provider);
            modules::SInvocation stop;
            stop.event = modules::EExecutionEvent::stop;
            TEST_EXPECT(fixture.tests, fixture.restrictions.begin_invocation(fixture.provider.instance, true));
            fixture.invoke(stop, fixture.progress);
            TEST_EXPECT(fixture.tests, fixture.restrictions.end_invocation());
        }
    }
#if MV_PLATFORM_WINDOWS
    using TSurfaceInfo = VkWin32SurfaceCreateInfoKHR;
    static constexpr const char* operation = "vkCreateWin32SurfaceKHR";
#else
    using TSurfaceInfo = VkXcbSurfaceCreateInfoKHR;
    static constexpr const char* operation = "vkCreateXcbSurfaceKHR";
#endif
    static VKAPI_ATTR VkResult VKAPI_CALL create(const VkInstance, const TSurfaceInfo* const info,
        const VkAllocationCallbacks* const allocator, VkSurfaceKHR* const surface)
    {
#if MV_PLATFORM_WINDOWS
        TEST_EXPECT(active->fixture.tests, (!allocator && !info->flags && !info->pNext &&
            (reinterpret_cast<std::uintptr_t>(info->hwnd) == 71u) && (reinterpret_cast<std::uintptr_t>(info->hinstance) == 72u)));
#else
        active->private_connection = info->connection;
        const SNative& native = active->fixture.native;
        TEST_EXPECT(active->fixture.tests, !allocator && !info->flags && !info->pNext &&
            (info->sType == VK_STRUCTURE_TYPE_XCB_SURFACE_CREATE_INFO_KHR) && (info->window == native.client) &&
            info->connection && (info->connection != native.connection) && !xcb_connection_has_error(info->connection));
#endif
        if (active->fail_surface)
        {
            return VK_ERROR_OUT_OF_HOST_MEMORY;
        }
        if (active->scenario == 24u) active->fixture.runtime->native_close();
        if (active->scenario == 25u) device_change(active, 3u);
        if (active->scenario == 26u) device_change(active, 8u);
        const std::uint64_t bits = ++active->surfaces;
        std::memcpy(surface, &bits, sizeof(*surface));
        return VK_SUCCESS;
    }
    static VKAPI_ATTR void VKAPI_CALL destroy(const VkInstance, const VkSurfaceKHR surface, const VkAllocationCallbacks* const allocator)
    {
        TEST_EXPECT(active->fixture.tests, (!allocator && surface &&
            (active->fixture.native.destroyed < active->fixture.native.created)));
#if MV_PLATFORM_LINUX
        TEST_EXPECT(active->fixture.tests, active->private_connection &&
            (xcb_get_file_descriptor(active->private_connection) >= 0));
        active->private_connection = nullptr;
#endif
        ++active->destroyed_surfaces;
    }
    static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL resolve(const VkInstance, const char* const name)
    {
        if (std::strcmp(name, operation) == 0)
        {
            return reinterpret_cast<PFN_vkVoidFunction>(&create);
        }
        if (std::strcmp(name, "vkDestroySurfaceKHR") == 0)
        {
            if (active->scenario == 22u) return nullptr;
            if ((active->scenario == 39u) && !active->deferred)
            {
                active->deferred = true;
                device_change(active, 8u);
            }
            return reinterpret_cast<PFN_vkVoidFunction>(&destroy);
        }
        return nullptr;
    }
};

void rendering_window_session(TTestContext& ctx)
{
#if MV_PLATFORM_LINUX
    if (!std::getenv("MORPHIC_TEST_XCB_DISPLAY"))
    {
        rendering::vulkan::CWindowSession window;
        TEST_EXPECT(ctx, window.begin() == rendering::vulkan::EDeviceOutcome::success);
        window.close();
        bool more{};
        rendering::CPlatformDependency dependency;
        TEST_EXPECT(ctx, window.progress({}, dependency, more) && !window.pending());
        return;
    }
#endif
    using namespace rendering::vulkan;
    for (unsigned scenario = 0u; scenario < 5u; ++scenario)
    {
        SFixture fixture{ ctx };
        fixture.native.pending_close = scenario == 1u;
        SRenderingSessionProbe probe{ fixture };
        probe.fail_surface = scenario == 4u;
        TEST_EXPECT(ctx, (probe.window.begin() == EDeviceOutcome::success));
        for (unsigned turn = 0u; !probe.window.ready() && !probe.window.closing() && (turn < 100u); ++turn)
        {
            probe.step();
            if ((scenario == 2u) && fixture.native.created) probe.window.close(true);
        }
        if ((scenario == 1u) || (scenario == 2u))
        {
            TEST_EXPECT(ctx, (probe.window.closing() && !probe.window.ready()));
        }
        else
        {
            TEST_EXPECT(ctx, probe.window.ready());
            SObservations observations;
            observations.enabled[0] = VK_KHR_SURFACE_EXTENSION_NAME;
#if MV_PLATFORM_WINDOWS
            observations.enabled[1] = VK_KHR_WIN32_SURFACE_EXTENSION_NAME;
#else
            observations.enabled[1] = VK_KHR_XCB_SURFACE_EXTENSION_NAME;
            bool verified{};
            for (unsigned turn = 0u; !verified && !probe.window.closing() && (turn < 100u); ++turn)
            {
                bool more{};
                verified = probe.window.verify_client(more);
                probe.step();
            }
            TEST_EXPECT(ctx, verified);
#endif
            observations.enabled_count = 2u;
            SAccess instance;
            instance.instance = reinterpret_cast<VkInstance>(std::uintptr_t{ 1u });
            instance.resolve = &SRenderingSessionProbe::resolve;
            instance.observations = &observations;
            const EDeviceOutcome created = probe.window.create_surface(instance, 1u);
            TEST_EXPECT(ctx, (created == (probe.fail_surface ? EDeviceOutcome::creation_failed : EDeviceOutcome::success)));
            if (scenario == 3u)
            {
                fixture.router.close_provider_admission(fixture.provider);
                modules::SInvocation stop;
                stop.event = modules::EExecutionEvent::stop;
                TEST_EXPECT(ctx, fixture.restrictions.begin_invocation(fixture.provider.instance, true));
                fixture.invoke(stop, fixture.progress);
                TEST_EXPECT(ctx, fixture.restrictions.end_invocation());
            }
            else if (probe.fail_surface) probe.window.close();
            else fixture.runtime->native_close();
            for (unsigned turn = 0u; !probe.window.closing() && (turn < 100u); ++turn) probe.step();
            TEST_EXPECT(ctx, (probe.window.closing() && !fixture.native.destroyed));
            for (unsigned turn = 0u; turn < 8u; ++turn) probe.step();
            if (!probe.fail_surface) TEST_EXPECT(ctx, (!fixture.native.destroyed && probe.window.surface()));
            TEST_EXPECT(ctx, probe.window.retire_surface());
        }
        for (unsigned turn = 0u; probe.window.pending() && (turn < 160u); ++turn) probe.step();
        fixture.step();
        TEST_EXPECT(ctx, (!probe.window.pending() && !probe.window.surface() && (fixture.native.destroyed == 1u)));
        TEST_EXPECT(ctx, (probe.surfaces == probe.destroyed_surfaces));
    }
}

void rendering_device_window_sessions(TTestContext& ctx, const unsigned first, const unsigned last,
    const bool pipeline = false)
{
#if MV_PLATFORM_LINUX
    if (!std::getenv("MORPHIC_TEST_XCB_DISPLAY"))
    {
        TEST_EXPECT(ctx, false);
        return;
    }
#endif
    for (unsigned scenario = first; scenario < last; ++scenario)
    {
        SFixture fixture{ ctx };
        fixture.native.pending_close = scenario == 4u;
        SRenderingSessionProbe probe{ fixture };
        if (!pipeline)
        {
            probe.scenario = scenario;
            probe.fail_surface = scenario == 23u;
            fixture.native.fail_create = scenario == 34u;
#if MV_PLATFORM_LINUX
            fixture.native.wrong_identity = scenario == 21u;
            fixture.native.stale_replacement = scenario == 40u;
#endif
        }
        const std::uint64_t acquired = fixture.submit(EWindowCommand::acquire_availability);
        fixture.step();
        const SPreparedServiceBorrow observer = fixture.prepared(acquired);
        TEST_EXPECT(ctx, (observer.view.descriptor && (observer.view.size == sizeof(SWindowAvailabilityViewV1)) &&
            (observer.view.version == 1u)));
        if (!observer.view.descriptor) return;
        probe.observer = static_cast<const SWindowAvailabilityViewV1*>(observer.view.descriptor);
        const ServiceNotificationRegistered registered = fixture.registration(observer);
        (void)fixture.submit(EWindowCommand::availability_ready,
            SWindowAvailabilityReady{ observer.borrow, registered.registration, { acquired } });
        fixture.step();
        TEST_EXPECT(ctx, (fixture.terminal(acquired) == EServiceStatus::success));
        const audit_tests::SDeviceWindowBridge bridge{ probe.communication, &probe,
            &SRenderingSessionProbe::device_step, &SRenderingSessionProbe::device_change, &SRenderingSessionProbe::resolve };
        if (pipeline) audit_tests::pipeline_window_cases(ctx, bridge, (scenario - 20u));
        else audit_tests::device_window_cases(ctx, bridge, scenario);
        fixture.step();
        const bool third_window = (probe.scenario == 31u) || (probe.scenario == 40u);
        const bool recovery = pipeline && (scenario == 112u);
        const unsigned expected_windows = third_window ? 3u : ((recovery || ((scenario >= 6u) && (scenario < 9u))) ? 2u : 1u);
        TEST_EXPECT(ctx, ((fixture.native.created == expected_windows) && (fixture.native.destroyed == expected_windows) &&
            (probe.surfaces == probe.destroyed_surfaces)));
        SWindowAvailabilitySnapshot snapshot;
        const EWindowRead expected_read = (probe.scenario == 34u) ? EWindowRead::failed : EWindowRead::success;
        TEST_EXPECT(ctx, ((probe.observer->state->read(snapshot) == expected_read) && !snapshot.window &&
            (snapshot.state == (((scenario == 5u) || (probe.scenario == 25u) || (probe.scenario == 34u) ||
                (scenario == 60u) || (scenario == 94u)) ?
                EWindowAvailability::unavailable : EWindowAvailability::no_window))));
        fixture.release(observer);
        fixture.step(); fixture.step();
        std::printf("Combined device/window scenario %u: native %u/%u surfaces %u/%u observer state %u revision %llu\n",
            scenario, fixture.native.created, fixture.native.destroyed, probe.surfaces, probe.destroyed_surfaces,
            static_cast<unsigned>(snapshot.state), static_cast<unsigned long long>(snapshot.revision));
    }
}

const SWindowAvailabilityViewV1* availability_view(TTestContext& ctx, const SPreparedServiceBorrow& borrow)
{
    const bool layout = borrow.view.descriptor && (borrow.view.size == sizeof(SWindowAvailabilityViewV1)) && (borrow.view.version == 1u);
    TEST_EXPECT(ctx, layout);
    if (!layout) return nullptr;
    const SWindowAvailabilityViewV1* const view = static_cast<const SWindowAvailabilityViewV1*>(borrow.view.descriptor);
    TEST_EXPECT(ctx, view->is_valid());
    return view->is_valid() ? view : nullptr;
}

void availability_startup_and_replacement(TTestContext& ctx)
{
    for (unsigned order = 0u; order < 2u; ++order)
    {
        SFixture f{ ctx };
        std::uint64_t created{};
        if (order)
        {
            created = f.submit(EWindowCommand::create_window, SCreateWindowV1{}, true);
            f.step();
            f.ready(created, true);
            f.step();
        }
        const std::uint64_t acquired = f.submit(EWindowCommand::acquire_availability);
        f.step();
        const SPreparedServiceBorrow observer = f.prepared(acquired);
        const SWindowAvailabilityViewV1* const view = availability_view(ctx, observer);
        if (!view) return;
        TEST_EXPECT(ctx, ((view->provider.value == f.provider.instance.value) && (view->consumer.value == f.client.instance.value)));
        SWindowAvailabilitySnapshot snapshot;
        TEST_EXPECT(ctx, (view->state->read(snapshot) == EWindowRead::success));
        TEST_EXPECT(ctx, (snapshot.state == (order ? EWindowAvailability::ready : EWindowAvailability::no_window)));
        const ServiceNotificationRegistered registered = f.registration(observer);
        const std::uint64_t ready = f.submit(EWindowCommand::availability_ready,
            SWindowAvailabilityReady{ observer.borrow, registered.registration, { acquired } });
        f.step();
        TEST_EXPECT(ctx, ((f.terminal(acquired) == EServiceStatus::success) && (f.terminal(ready) == EServiceStatus::success) && registered.reader.pending()));
        registered.reader.clear_pending();
        //  The handshake budget does not expire a ready no-window subscription.
        f.clock.time += UINT64_C(6000000000);
        f.step();
        TEST_EXPECT(ctx, (view->state->read(snapshot) == EWindowRead::success));
        if (!order)
        {
            created = f.submit(EWindowCommand::create_window, SCreateWindowV1{}, true);
            f.step();
            TEST_EXPECT(ctx, ((view->state->read(snapshot) == EWindowRead::success) && (snapshot.state == EWindowAvailability::preparing)));
            f.ready(created, true);
            f.step();
        }
        TEST_EXPECT(ctx, ((view->state->read(snapshot) == EWindowRead::success) && (snapshot.state == EWindowAvailability::ready)));
        const std::uint64_t first_window = snapshot.window, revision = snapshot.revision;
        const std::uint64_t first_source = f.progress.native_source.generation;
        const SPreparedServiceBorrow window = f.prepared(created, true);
        const std::uint64_t denied = f.submit(EWindowCommand::request_close, SWindowRequest{ { first_window } });
        f.step();
        TEST_EXPECT(ctx, (f.terminal(denied) == EServiceStatus::invalid_request));
        f.release(window, true);
        f.step(); f.step();
        TEST_EXPECT(ctx, (first_source && !f.progress.native_source.generation));
        //  The observer remains protected while the actual native window retires.
        TEST_EXPECT(ctx, ((f.native.destroyed == 1u) && (view->state->read(snapshot) == EWindowRead::success) &&
            (snapshot.state == EWindowAvailability::no_window) && !snapshot.window && (snapshot.revision > revision)));
        registered.reader.clear_pending();
        const std::uint64_t replacement = f.submit(EWindowCommand::create_window, SCreateWindowV1{}, true);
        f.step();
        f.ready(replacement, true);
        f.step();
        TEST_EXPECT(ctx, (f.progress.native_source.generation > first_source));
        //  Coalesced wake is rechecked against current state, never an old token.
        registered.reader.clear_pending();
        TEST_EXPECT(ctx, ((view->state->read(snapshot) == EWindowRead::success) && (snapshot.state == EWindowAvailability::ready) &&
            snapshot.window && (snapshot.window != first_window)));
        f.release(observer);
        f.step(); f.step();
        TEST_EXPECT(ctx, ((f.native.destroyed == 1u) && (platform::runtime::SPlatformTestAccess::uses(*f.runtime) == 1u)));
    }
}

void availability_capacity_and_authentication(TTestContext& ctx)
{
    SFixture f{ ctx };
    std::uint64_t acquisitions[8]{};
    for (std::uint64_t& acquisition : acquisitions) acquisition = f.submit(EWindowCommand::acquire_availability);
    const std::uint64_t excess = f.submit(EWindowCommand::acquire_availability);
    f.step();
    TEST_EXPECT(ctx, (f.terminal(excess) == EServiceStatus::busy));
    const SPreparedServiceBorrow observer = f.prepared(acquisitions[0]);
    const SWindowAvailabilityViewV1* const view = availability_view(ctx, observer);
    if (!view) return;
    const ServiceNotificationRegistered registered = f.registration(observer);
    SWindowAvailabilityReady request{ observer.borrow, registered.registration, { acquisitions[0] } };
    const std::uint64_t foreign = f.submit(EWindowCommand::availability_ready, request, true);
    request.acquisition.value = acquisitions[1];
    const std::uint64_t stale = f.submit(EWindowCommand::availability_ready, request);
    f.step();
    TEST_EXPECT(ctx, ((f.terminal(foreign, true) == EServiceStatus::invalid_request) && (f.terminal(stale) == EServiceStatus::stale)));
    request.acquisition.value = acquisitions[0];
    const std::uint64_t created = f.submit(EWindowCommand::create_window, SCreateWindowV1{}, true);
    f.step();
    f.ready(created, true);
    const std::uint64_t ready = f.submit(EWindowCommand::availability_ready, request);
    f.step();
    SWindowAvailabilitySnapshot snapshot;
    TEST_EXPECT(ctx, ((f.terminal(ready) == EServiceStatus::success) && registered.reader.pending() &&
        (view->state->read(snapshot) == EWindowRead::success) && (snapshot.state == EWindowAvailability::ready)));
    f.router.release_borrow(f.client, { f.route, observer.borrow });
    f.step();
    TEST_EXPECT(ctx, ((platform::runtime::SPlatformTestAccess::observers(*f.runtime) == 8u) &&
        (platform::runtime::SPlatformTestAccess::observers(*f.runtime, true) == 1u)));
    const std::uint64_t still_full = f.submit(EWindowCommand::acquire_availability);
    f.step();
    TEST_EXPECT(ctx, (f.terminal(still_full) == EServiceStatus::busy));
    f.router.quiesce_borrow(f.client, { f.route, observer.borrow });
    f.step(); f.step();
    TEST_EXPECT(ctx, (!f.native.destroyed && (platform::runtime::SPlatformTestAccess::uses(*f.runtime) == 1u)));
    const std::uint64_t reused = f.submit(EWindowCommand::acquire_availability);
    f.step();
    TEST_EXPECT(ctx, f.prepared(reused).view.descriptor);
    f.clock.time += UINT64_C(5000000001);
    f.step();
    const std::uint64_t late = f.submit(EWindowCommand::availability_ready, request);
    f.step();
    TEST_EXPECT(ctx, (f.terminal(late) == EServiceStatus::stale));
}

void availability_exhaustion(TTestContext& ctx)
{
    CWindowAvailabilityPublication publication;
    SWindowAvailabilitySnapshot value{ 1u, 101u, 201u, EWindowAvailability::ready, 0u }, read;
    TEST_EXPECT(ctx, publication.publish(value));
    SWindowAvailabilityTestAccess::exhaust(publication);
    value.revision = 2u;
    TEST_EXPECT(ctx, !publication.publish(value));
    TEST_EXPECT(ctx, ((publication.read(read) == EWindowRead::failed) && (read.state == EWindowAvailability::unavailable) && (read.revision == 2u)));
    TEST_EXPECT(ctx, !publication.publish(value));
    SFixture f{ ctx };
    const std::uint64_t acquired = f.submit(EWindowCommand::acquire_availability);
    f.step();
    const SPreparedServiceBorrow observer = f.prepared(acquired);
    const SWindowAvailabilityViewV1* const view = availability_view(ctx, observer);
    if (!view) return;
    platform::runtime::SPlatformTestAccess::exhaust_availability(*f.runtime);
    TEST_EXPECT(ctx, (f.runtime->failed() && (view->state->read(read) == EWindowRead::failed) && (read.revision == UINT64_MAX) &&
        (read.state == EWindowAvailability::unavailable)));
    f.release(observer);
    f.step();
}

void availability_cancel_and_provider_retirement(TTestContext& ctx)
{
    for (unsigned phase = 0u; phase < 2u; ++phase)
    {
        SFixture f{ ctx };
        const std::uint64_t created = f.submit(EWindowCommand::create_window, SCreateWindowV1{}, true);
        f.step();
        f.ready(created, true);
        f.step();
        const SPreparedServiceBorrow creator = f.prepared(created, true);
        const SWindowViewV1& window = *static_cast<const SWindowViewV1*>(creator.view.descriptor);
        f.prepare_busy = phase == 0u;
        const std::uint64_t acquired = f.submit(EWindowCommand::acquire_availability);
        f.step();
        const SPreparedServiceBorrow observer = f.prepared(acquired);
        TEST_EXPECT(ctx, ((observer.borrow.value != 0u) == (phase != 0u)));
        TEST_EXPECT(ctx, (platform::runtime::SPlatformTestAccess::observers(*f.runtime) == 1u));
        f.completion_busy = true;
        f.router.cancel_request(f.client, { f.route, { acquired } });
        f.step();
        std::printf("Availability cancel phase %u: retained %u closing %u terminal %u while provider output is busy\n",
            phase, platform::runtime::SPlatformTestAccess::observers(*f.runtime),
            platform::runtime::SPlatformTestAccess::observers(*f.runtime, true), static_cast<unsigned>(f.terminal(acquired)));
        TEST_EXPECT(ctx, ((platform::runtime::SPlatformTestAccess::observers(*f.runtime, true) == 1u) &&
            (f.terminal(acquired) == EServiceStatus::cancelled)));
        f.prepare_busy = false;
        f.step();
        if (observer.borrow.value) f.release(observer);
        f.step();
        f.completion_busy = false;
        f.step(); f.step();
        SWindowSnapshot snapshot;
        TEST_EXPECT(ctx, ((f.terminal(acquired) == EServiceStatus::cancelled) &&
            !platform::runtime::SPlatformTestAccess::observers(*f.runtime) &&
            !f.native.destroyed && (platform::runtime::SPlatformTestAccess::uses(*f.runtime) == 1u) &&
            (window.state->read(snapshot) == EWindowRead::success) && (snapshot.phase == EWindowPhase::open)));
    }
    SFixture f{ ctx };
    const std::uint64_t acquired = f.submit(EWindowCommand::acquire_availability);
    f.step();
    const SPreparedServiceBorrow observer = f.prepared(acquired);
    const SWindowAvailabilityViewV1* const view = availability_view(ctx, observer);
    if (!view) return;
    const ServiceNotificationRegistered registered = f.registration(observer);
    (void)f.submit(EWindowCommand::availability_ready,
        SWindowAvailabilityReady{ observer.borrow, registered.registration, { acquired } });
    f.step();
    TEST_EXPECT(ctx, (f.terminal(acquired) == EServiceStatus::success));
    f.router.close_provider_admission(f.provider);
    modules::SInvocation stop;
    stop.event = modules::EExecutionEvent::stop;
    TEST_EXPECT(ctx, f.restrictions.begin_invocation(f.provider.instance, true));
    f.invoke(stop, f.progress);
    TEST_EXPECT(ctx, f.restrictions.end_invocation());
    f.step();
    SWindowAvailabilitySnapshot snapshot;
    TEST_EXPECT(ctx, (!f.runtime->stopped() && !f.router.provider_borrows_retired(f.provider) &&
        (platform::runtime::SPlatformTestAccess::observers(*f.runtime, true) == 1u) &&
        (view->state->read(snapshot) == EWindowRead::success) && (snapshot.state == EWindowAvailability::unavailable)));
    f.release(observer);
    for (unsigned turn = 0u; !f.runtime->stopped() && (turn < 40u); ++turn) f.step();
    TEST_EXPECT(ctx, (f.runtime->stopped() && f.router.provider_borrows_retired(f.provider)));
}

void availability_notification_failure(TTestContext& ctx)
{
    for (unsigned phase = 0u; phase < 2u; ++phase)
    {
        threading::CWaitPredicate predicate;
        TEST_EXPECT(ctx, predicate.acquire_control());
        SFixture f{ ctx };
        const std::uint64_t healthy_acquired = f.submit(EWindowCommand::acquire_availability, nullptr, 0u, true);
        const std::uint64_t failed_acquired = f.submit(EWindowCommand::acquire_availability);
        f.step();
        const SPreparedServiceBorrow healthy = f.prepared(healthy_acquired, true), failed = f.prepared(failed_acquired);
        const SWindowAvailabilityViewV1* const view = availability_view(ctx, healthy);
        if (!view) return;
        const ServiceNotificationRegistered healthy_registration = f.registration(healthy, true);
        threading::CWaitPredicate* const previous_target = f.client.endpoint->wait_target;
        f.client.endpoint->wait_target = &predicate;
        const ServiceNotificationRegistered failed_registration = f.registration(failed);
        f.client.endpoint->wait_target = previous_target;
        TEST_EXPECT(ctx, (failed_registration.status == EServiceStatus::success));
        (void)f.submit(EWindowCommand::availability_ready,
            SWindowAvailabilityReady{ healthy.borrow, healthy_registration.registration, { healthy_acquired } }, true);
        //  Only this pinned notification uses the deliberately failed wake target.
        //  Ordinary Host replies and the other subscriber retain their real target.
        if (phase == 0u) predicate.release_control();
        const std::uint64_t failed_ready = f.submit(EWindowCommand::availability_ready,
            SWindowAvailabilityReady{ failed.borrow, failed_registration.registration, { failed_acquired } });
        f.step();
        if (phase)
        {
            TEST_EXPECT(ctx, ((f.terminal(failed_acquired) == EServiceStatus::success) && failed_registration.reader.pending()));
            failed_registration.reader.clear_pending();
            predicate.release_control();
        }
        const std::uint64_t created = f.submit(EWindowCommand::create_window, SCreateWindowV1{}, true);
        f.step();
        f.ready(created, true);
        f.step();
        SWindowAvailabilitySnapshot snapshot;
        TEST_EXPECT(ctx, (failed_registration.reader.failed() && !healthy_registration.reader.failed() &&
            healthy_registration.reader.pending() && (f.terminal(healthy_acquired, true) == EServiceStatus::success) &&
            (f.terminal(failed_acquired) == (phase ? EServiceStatus::success : EServiceStatus::delivery_failed)) &&
            (f.terminal(failed_ready) == (phase ? EServiceStatus::success : EServiceStatus::delivery_failed)) &&
            (platform::runtime::SPlatformTestAccess::observers(*f.runtime, true) == 1u)));
        f.release(failed);
        f.step(); f.step();
        healthy_registration.reader.clear_pending();
        TEST_EXPECT(ctx, (!f.runtime->failed() && !f.native.destroyed &&
            (platform::runtime::SPlatformTestAccess::uses(*f.runtime) == 1u) &&
            (platform::runtime::SPlatformTestAccess::observers(*f.runtime) == 1u) &&
            (view->state->read(snapshot) == EWindowRead::success) && (snapshot.state == EWindowAvailability::ready) &&
            (snapshot.provider == f.provider.instance.value) && snapshot.window));
    }
}

void window_publication_limits(TTestContext& ctx)
{
    CWindowPublication state;
    SWindowSnapshot value, read;
    TEST_EXPECT(ctx, (state.read(read) == EWindowRead::retry));
    SWindowTestAccess::seed(state, (static_cast<std::uint64_t>(UINT32_MAX - 1u) << 1u));
    value.close_request = UINT64_MAX;
    value.origin_x = -2000;
    TEST_EXPECT(ctx, state.publish(value, true));
    TEST_EXPECT(ctx, state.publish(value, false));
    TEST_EXPECT(ctx, ((state.read(read) == EWindowRead::success) && (read.revision > UINT32_MAX) &&
        (read.presentation_revision == UINT32_MAX) && (read.origin_x == -2000) && (read.close_request == UINT64_MAX)));
    SWindowTestAccess::retry(state);
    TEST_EXPECT(ctx, (state.read(read) == EWindowRead::retry));
    SWindowTestAccess::seed(state, (UINT64_MAX - 3u));
    TEST_EXPECT(ctx, !state.publish(value, true));
    TEST_EXPECT(ctx, ((state.read(read) == EWindowRead::failed) && (read.phase == EWindowPhase::closing) &&
        (read.presentation_revision == read.revision) && (read.revision == (UINT64_MAX >> 1u))));
    TEST_EXPECT(ctx, !state.publish(value, false));

    SWindowViewV1 view;
    view.provider.value = view.window.value = 1u;
    view.state = &state;
    view.kind = ENativeWindow::x11;
    view.x11 = { ":91", 3u, 0u, 1u, 2u, 3u, { 0u, 1u, 0u, 0u } };
    TEST_EXPECT(ctx, view.is_valid());
    view.native_instance = 1u;
    TEST_EXPECT(ctx, !view.is_valid());
    view.native_instance = 0u;
    ++view.x11.length;
    TEST_EXPECT(ctx, !view.is_valid());
    --view.x11.length;
    view.x11.identity[1] = 0u;
    TEST_EXPECT(ctx, !view.is_valid());
}

void filtered_observations(TTestContext& ctx)
{
    for (const std::uint32_t interests : { k_focus, k_visibility, k_geometry, k_all_interests })
    {
        SFixture f{ ctx };
        SCreateWindowV1 create;
        create.interests = interests;
        const std::uint64_t created = f.submit(EWindowCommand::create_window, create);
        f.step();
        const auto first = f.prepared(created);
        TEST_EXPECT(ctx, first.view.descriptor);
        if (!first.view.descriptor) return;
        const auto& view = *static_cast<const SWindowViewV1*>(first.view.descriptor);
        const auto registered = f.registration(first);
        (void)f.submit(EWindowCommand::window_ready, SWindowReady{ view.window, first.borrow, registered.registration });
        f.step();
        SWindowObservation value = f.runtime->observation();
        const auto check = [&](const std::uint32_t category)
        {
            registered.reader.clear_pending();
            f.runtime->native_observation(value);
            TEST_EXPECT(ctx, (registered.reader.pending() == ((interests & category) != 0u)));
            registered.reader.clear_pending();
            f.runtime->native_observation(value);
            TEST_EXPECT(ctx, !registered.reader.pending());
        };
        value.focus = EObservation::no;
        check(k_focus);
        value.maximised_x = EObservation::yes;
        check(k_visibility);
        value.origin_valid = 1u;
        check(k_geometry);
        value.origin_y = -200;
        check(k_geometry);
        value.dpi_source = EDpiSource::window;
        check(k_geometry);
        value.mode = EWindowMode::fullscreen_windowed;
        check(k_visibility);
        SWindowSnapshot snapshot;
        TEST_EXPECT(ctx, ((view.state->read(snapshot) == EWindowRead::success) && snapshot.drawable() &&
            (snapshot.mode == EWindowMode::fullscreen_windowed) && (view.creation.established == EWindowMode::windowed)));
        f.release(first);
    }
}

void window_interests(TTestContext& ctx)
{
    SFixture f{ ctx };
    SCreateWindowV1 create;
    create.interests = UINT32_MAX;
    const std::uint64_t invalid = f.submit(EWindowCommand::create_window, create);
    const std::uint64_t empty = f.submit(EWindowCommand::create_window);
    f.step();
    TEST_EXPECT(ctx, ((f.terminal(invalid) == EServiceStatus::invalid_request) &&
        (f.terminal(empty) == EServiceStatus::invalid_request) && !f.native.created));
    create.interests = 0u;
    create.mode = EWindowMode::fullscreen_windowed;
    f.native.initially_minimised = true;
    const std::uint64_t created = f.submit(EWindowCommand::create_window, create);
    f.step();
    const auto first = f.prepared(created);
    TEST_EXPECT(ctx, first.view.descriptor);
    if (!first.view.descriptor) return;
    const auto& view = *static_cast<const SWindowViewV1*>(first.view.descriptor);
    TEST_EXPECT(ctx, (view.is_valid() && view.creation.fallback && (view.creation.requested == create.mode) &&
        (view.creation.established == EWindowMode::windowed)));
    SWindowSnapshot snapshot;
    TEST_EXPECT(ctx, ((view.state->read(snapshot) == EWindowRead::success) && !snapshot.drawable() &&
        snapshot.extent_valid && !snapshot.origin_valid && (snapshot.pixel_width == 1920u)));
    SAcquireWindowV1 acquire{ view.window };
    acquire.interests = UINT32_MAX;
    const std::uint64_t bad = f.submit(EWindowCommand::acquire_window, acquire, true);
    acquire.interests = k_presentation;
    const std::uint64_t acquired = f.submit(EWindowCommand::acquire_window, acquire, true);
    f.step();
    TEST_EXPECT(ctx, (f.terminal(bad, true) == EServiceStatus::invalid_request));
    const auto second = f.prepared(acquired, true);
    TEST_EXPECT(ctx, second.view.descriptor);
    if (!second.view.descriptor) return;
    const auto& other = *static_cast<const SWindowViewV1*>(second.view.descriptor);
    TEST_EXPECT(ctx, (other.is_valid() && !other.controller && (other.state == view.state) && other.creation.fallback));
    const auto lifecycle = f.registration(first);
    const auto presentation = f.registration(second, true);
    (void)f.submit(EWindowCommand::window_ready, SWindowReady{ view.window, second.borrow, presentation.registration }, true);
    (void)f.submit(EWindowCommand::window_ready, SWindowReady{ view.window, first.borrow, lifecycle.registration });
    f.step();
    TEST_EXPECT(ctx, (lifecycle.reader.pending() && presentation.reader.pending()));
    lifecycle.reader.clear_pending();
    presentation.reader.clear_pending();
    SWindowObservation value = snapshot;
    value.origin_valid = 1u;
    value.origin_x = -50;
    value.focus = EObservation::yes;
    value.maximised_y = EObservation::no;
    value.dpi = 120u;
    f.runtime->native_observation(value);
    f.runtime->native_observation(value);
    const std::uint64_t initial = snapshot.revision;
    TEST_EXPECT(ctx, (!lifecycle.reader.pending() && !presentation.reader.pending() &&
        (view.state->read(snapshot) == EWindowRead::success) && (snapshot.revision == (initial + 1u)) &&
        (snapshot.presentation_revision == initial) && (snapshot.logical_width == 1536u)));
    value.pixel_width = 1601u;
    f.runtime->native_observation(value);
    TEST_EXPECT(ctx, (presentation.reader.pending() && (view.state->read(snapshot) == EWindowRead::success) &&
        !snapshot.drawable() && (snapshot.logical_width == 1281u)));
    value.visibility = EVisibility::shown;
    f.runtime->native_observation(value);
    //  Clear after a coalesced update, then recheck the durable revision.
    presentation.reader.clear_pending();
    TEST_EXPECT(ctx, ((view.state->read(snapshot) == EWindowRead::success) && snapshot.drawable() &&
        (snapshot.presentation_revision == (initial + 3u))));
    observe_extent(*f.runtime, 0u, 0u, 96u, true);
    TEST_EXPECT(ctx, ((view.state->read(snapshot) == EWindowRead::success) && !snapshot.drawable() &&
        (snapshot.pixel_width == 1601u) && (snapshot.dpi == 120u) && (snapshot.origin_x == -50)));
    f.runtime->native_observation(value);
    TEST_EXPECT(ctx, (!lifecycle.reader.pending() && presentation.reader.pending() &&
        (view.state->read(snapshot) == EWindowRead::success) && snapshot.drawable() &&
        (snapshot.presentation_revision == (initial + 5u))));
    presentation.reader.clear_pending();
    f.runtime->invalidate_presentation();
    TEST_EXPECT(ctx, (presentation.reader.pending() && !lifecycle.reader.pending()));
    presentation.reader.clear_pending();
    f.runtime->native_close();
    TEST_EXPECT(ctx, (presentation.reader.pending() && lifecycle.reader.pending()));
    lifecycle.reader.clear_pending();
    (void)f.submit(EWindowCommand::answer_close, SAnswerClose{ view.window, 1u, 0u, 0u });
    f.step();
    TEST_EXPECT(ctx, lifecycle.reader.pending());
    lifecycle.reader.clear_pending();
    f.runtime->native_failure(7u);
    TEST_EXPECT(ctx, (lifecycle.reader.pending() && (view.state->read(snapshot) == EWindowRead::failed)));
    f.release(second, true);
    f.release(first);
}

void coherent_state_and_close(TTestContext& ctx)
{
    SFixture f{ ctx };
    f.native.pending_close = true;
    const auto created = f.submit(EWindowCommand::create_window, SCreateWindowV1{});
    f.step();
    const auto first = f.prepared(created);
    TEST_EXPECT(ctx, (first.view.descriptor && (f.native.created == 1u)));
    if (!first.view.descriptor) return;
    const auto& view = *static_cast<const SWindowViewV1*>(first.view.descriptor);
    TEST_EXPECT(ctx, (view.is_valid() && view.controller));
    SWindowSnapshot snapshot;
    TEST_EXPECT(ctx, ((view.state->read(snapshot) == EWindowRead::success) && (snapshot.phase == EWindowPhase::close_pending)));
    TEST_EXPECT(ctx, ((snapshot.logical_width == 1280u) && (snapshot.logical_height == 720u) && (snapshot.pixel_width == 1920u) && (snapshot.dpi == 144u)));
    const auto initial = f.registration(first);
    TEST_EXPECT(ctx, !initial.reader.pending());
    const auto ready = f.submit(EWindowCommand::window_ready, SWindowReady{ view.window, first.borrow, initial.registration });
    f.step();
    TEST_EXPECT(ctx, (initial.reader.pending() && (f.terminal(created) == EServiceStatus::success) && (f.terminal(ready) == EServiceStatus::success)));
    const auto acquired = f.submit(EWindowCommand::acquire_window, SAcquireWindowV1{ view.window }, true);
    f.step();
    const auto second = f.prepared(acquired, true);
    f.ready(acquired, true);
    f.step();
    const auto foreign = f.submit(EWindowCommand::answer_close, SAnswerClose{ view.window, snapshot.close_request, 1u, 0u }, true);
    const auto rejected = f.submit(EWindowCommand::answer_close, SAnswerClose{ view.window, snapshot.close_request, 0u, 0u });
    f.step();
    TEST_EXPECT(ctx, ((f.terminal(foreign, true) == EServiceStatus::invalid_request) && (f.terminal(rejected) == EServiceStatus::success)));
    initial.reader.clear_pending();
    observe_extent(*f.runtime, 800u, 600u, 96u, false);
    f.runtime->native_close();
    f.runtime->native_close();
    TEST_EXPECT(ctx, (initial.reader.pending() && (view.state->read(snapshot) == EWindowRead::success) && (snapshot.close_request == 2u)));
    const auto stale = f.submit(EWindowCommand::answer_close, SAnswerClose{ view.window, 1u, 1u, 0u });
    const auto accepted = f.submit(EWindowCommand::answer_close, SAnswerClose{ view.window, 2u, 1u, 0u });
    f.step();
    TEST_EXPECT(ctx, ((f.terminal(stale) == EServiceStatus::stale) && (f.terminal(accepted) == EServiceStatus::success)));
    TEST_EXPECT(ctx, ((view.state->read(snapshot) == EWindowRead::success) && (snapshot.phase == EWindowPhase::closing)));
    f.release(first);
    f.step(); f.step();
    TEST_EXPECT(ctx, ((f.native.destroyed == 0u) && (platform::runtime::SPlatformTestAccess::uses(*f.runtime) == 1u)));
    f.release(second, true);
    f.step(); f.step();
    TEST_EXPECT(ctx, ((f.native.destroyed == 1u) && !f.runtime->stopped()));
}

void preparation_with_live_window(TTestContext& ctx)
{
    SFixture fixture{ ctx };
    const std::uint64_t created = fixture.submit(EWindowCommand::create_window, SCreateWindowV1{});
    fixture.step();
    const auto borrow = fixture.prepared(created);
    TEST_EXPECT(ctx, borrow.view.descriptor);
    if (!borrow.view.descriptor) return;
    fixture.ready(created);
    fixture.step();
    const auto& view = *static_cast<const SWindowViewV1*>(borrow.view.descriptor);
    fixture.cancel_requested.store(1u);
    TEST_EXPECT(ctx, fixture.runtime->maintain_native());
    modules::SInvocation event;
    modules::SExecutionProgress progress;
    event.event = modules::EExecutionEvent::admission_closed;
    event.notification.scope = modules::EPreparationScope::global;
    fixture.invoke(event, progress);
    SWindowSnapshot snapshot;
    TEST_EXPECT(ctx, (view.is_valid() && (view.state->read(snapshot) == EWindowRead::success) &&
        (snapshot.phase != EWindowPhase::closing) && !fixture.native.destroyed));
    event.event = modules::EExecutionEvent::prepare_shutdown;
    event.notification.preparation = 91u;
    event.notification.aggregate = 92u;
    fixture.invoke(event, progress);
    TEST_EXPECT(ctx, ((progress.preparation == 91u) && (progress.disposition == modules::EPreparationDisposition::pending) &&
        !progress.work_complete && !fixture.native.destroyed));
    event.event = modules::EExecutionEvent::membership_settled;
    fixture.invoke(event, progress);
    TEST_EXPECT(ctx, (progress.disposition == modules::EPreparationDisposition::pending));
    fixture.release(borrow);
    fixture.step();
    fixture.step();
    TEST_EXPECT(ctx, ((fixture.progress.disposition == modules::EPreparationDisposition::complete) &&
        (fixture.native.destroyed == 1u) && !fixture.progress.work_complete));
}

void facade_output_pressure(TTestContext& ctx)
{
    SFixture f{ ctx };
    f.transport_busy = true;
    const std::uint64_t created = f.submit(EWindowCommand::create_window, SCreateWindowV1{});
    f.step(2u);
    TEST_EXPECT(ctx, (!f.prepared(created).view.descriptor && !f.runtime->failed()));
    TEST_EXPECT(ctx, (f.progress.work_pending == 0u));
    f.transport_busy = false;
    f.step();
    TEST_EXPECT(ctx, (f.prepared(created).view.descriptor && (f.native.created == 1u)));
    f.ready(created);
    f.step();
    TEST_EXPECT(ctx, (f.terminal(created) == EServiceStatus::success));
}

void fifo_capacity_and_late_ready(TTestContext& ctx)
{
    SFixture f{ ctx };
    const auto created = f.submit(EWindowCommand::create_window, SCreateWindowV1{});
    f.step();
    const auto prepared = f.prepared(created);
    if (!prepared.view.descriptor)
    {
        TEST_EXPECT(ctx, false);
        return;
    }
    const auto window = static_cast<const SWindowViewV1*>(prepared.view.descriptor)->window;
    std::uint64_t acquisitions[32]{ created };
    for (unsigned index = 1u; index < 32u; ++index)
    {
        acquisitions[index] = f.submit(EWindowCommand::acquire_window, SAcquireWindowV1{ window });
    }
    f.step();
    TEST_EXPECT(ctx, (platform::runtime::SPlatformTestAccess::uses(*f.runtime) == 32u));
    const auto excess = f.submit(EWindowCommand::acquire_window, SAcquireWindowV1{ window });
    for (const auto acquisition : acquisitions)
    {
        f.ready(acquisition);
    }
    f.step();
    TEST_EXPECT(ctx, (f.terminal(excess) == EServiceStatus::busy));
    for (const auto acquisition : acquisitions)
    {
        TEST_EXPECT(ctx, (f.terminal(acquisition) == EServiceStatus::success));
    }
    TEST_EXPECT(ctx, ((f.clock.time == 100u) && (f.native.created == 1u) && !f.runtime->failed()));
}

void asynchronous_establishment(TTestContext& ctx)
{
    using platform::runtime::SPlatformTestAccess;
    SFixture f{ ctx };
    f.native.delay = f.native.pending_close = true;
    f.native.deadline = f.clock.time + 7000000u;
    const std::uint64_t created = f.submit(EWindowCommand::create_window, SCreateWindowV1{});
    f.step();
    const auto& record = SPlatformTestAccess::window(*f.runtime);
    const SWindowToken token = record.token;
    const std::uint64_t generation = f.progress.native_source.generation;
    TEST_EXPECT(ctx, (generation && !record.native.handle && !record.confirmed && !f.progress.work_pending &&
        (f.progress.next_wake_ns == 7000000u) && !f.prepared(created).borrow.value && !f.terminal_count(created)));
    const std::uint64_t occupied = f.submit(EWindowCommand::create_window, SCreateWindowV1{}, true);
    const std::uint64_t early = f.submit(EWindowCommand::acquire_window, SAcquireWindowV1{ token }, true);
    f.clock.time += 2000000u;
    f.native.pending_events = true;
    f.step();
    TEST_EXPECT(ctx, ((f.terminal(occupied, true) == EServiceStatus::occupied) &&
        (f.terminal(early, true) == EServiceStatus::busy) && f.progress.work_pending &&
        (f.native.remaining == 4998000000u) && !f.prepared(created).borrow.value));
    f.native.pending_events = false;
    f.native.confirm = true;
    f.step();
    const auto first = f.prepared(created);
    TEST_EXPECT(ctx, (record.confirmed && !f.progress.work_pending && first.view.descriptor &&
        (f.progress.native_source.generation == generation) && (f.progress.next_wake_ns == 4998000000u)));
    if (!first.view.descriptor) return;
    SWindowSnapshot snapshot;
    TEST_EXPECT(ctx, ((record.publication.read(snapshot) == EWindowRead::success) &&
        (snapshot.phase == EWindowPhase::close_pending) && (snapshot.close_request == 1u)));
    const std::uint64_t acquired = f.submit(EWindowCommand::acquire_window, SAcquireWindowV1{ token }, true);
    f.step();
    f.ready(acquired, true);
    f.step();
    TEST_EXPECT(ctx, ((f.terminal(acquired, true) == EServiceStatus::success) && !f.terminal_count(created)));
    f.router.cancel_request(f.client, { f.route, { created } });
    f.step();
    TEST_EXPECT(ctx, ((f.terminal(created) == EServiceStatus::cancelled) && (f.terminal_count(created) == 1u) &&
        (record.snapshot.phase == EWindowPhase::closing) && !f.native.destroyed));
    f.release(first);
    f.step();
    TEST_EXPECT(ctx, (!f.native.destroyed && f.progress.native_source.generation));
    f.release(f.prepared(acquired, true), true);
    f.step();
    TEST_EXPECT(ctx, ((f.native.destroyed == 1u) && !f.progress.native_source.generation));
}

void preparation_failures(TTestContext& ctx)
{
    using platform::runtime::SPlatformTestAccess;
    for (unsigned scenario = 0u; scenario < 5u; ++scenario)
    {
        SFixture f{ ctx };
        f.native.delay = true;
        const std::uint64_t request = f.submit(EWindowCommand::create_window, SCreateWindowV1{});
        f.step();
        const std::uint64_t generation = f.progress.native_source.generation;
        TEST_EXPECT(ctx, (generation && (f.progress.next_wake_ns == 5000000000u)));
        EServiceStatus expected = EServiceStatus::native_failure;
        if (scenario == 0u)
        {
            f.fault(generation);
            const auto& failure = SPlatformTestAccess::window(*f.runtime).failure;
            TEST_EXPECT(ctx, ((failure.domain == platform::native::EWindowDomain::poll_events) &&
                (failure.code == 17u) && (failure.operation == platform::native::EWindowOperation::wait_source)));
        }
        else if (scenario == 1u)
        {
            f.clock.time += 5000000000u;
            f.native.confirm = true;
            expected = EServiceStatus::timed_out;
        }
        else if (scenario == 2u)
        {
            f.router.cancel_request(f.client, { f.route, { request } });
            f.native.confirm = true;
            expected = EServiceStatus::cancelled;
        }
        else if (scenario == 3u) f.native.fail_dispatch = true;
        else
        {
            f.native.confirm = f.native.stop_during_dispatch = true;
            expected = EServiceStatus::closing;
        }
        f.step();
        TEST_EXPECT(ctx, ((f.terminal(request) == expected) && (f.terminal_count(request) == 1u) &&
            !f.prepared(request).borrow.value && !f.runtime->failed() && !f.progress.native_source.generation &&
            (f.native.destroyed == 1u) && !SPlatformTestAccess::uses(*f.runtime)));
        if (scenario == 4u) continue;
        f.native.delay = f.native.fail_dispatch = false;
        const std::uint64_t replacement = f.submit(EWindowCommand::create_window, SCreateWindowV1{});
        f.step();
        TEST_EXPECT(ctx, (f.prepared(replacement).borrow.value && (f.progress.native_source.generation > generation)));
        f.fault(generation);
        TEST_EXPECT(ctx, (!f.runtime->failed() && (f.progress.native_source.generation > generation)));
        f.release(f.prepared(replacement));
    }
}

void cancellation_boundaries(TTestContext& ctx)
{
    using platform::runtime::SPlatformTestAccess;
    for (const bool secondary : { false, true })
    {
        SFixture f{ ctx };
        if (secondary)
        {
            (void)f.submit(EWindowCommand::create_window, SCreateWindowV1{}, true);
            f.step();
        }
        const SWindowToken token = SPlatformTestAccess::window(*f.runtime).token;
        const std::uint64_t request = secondary ?
            f.submit(EWindowCommand::acquire_window, SAcquireWindowV1{ token }) :
            f.submit(EWindowCommand::create_window, SCreateWindowV1{});
        f.progress_routes(); // Delivered, still ahead of cancellation in the provider FIFO.
        f.router.cancel_request(f.client, { f.route, { request } });
        f.step();
        TEST_EXPECT(ctx, ((f.terminal(request) == EServiceStatus::cancelled) && (f.terminal_count(request) == 1u) &&
            !f.prepared(request).borrow.value && (f.native.created == (secondary ? 1u : 0u)) &&
            (SPlatformTestAccess::uses(*f.runtime) == (secondary ? 1u : 0u)) && !f.native.destroyed));
    }
    for (unsigned stage = 0u; stage < 3u; ++stage)
    {
        SFixture f{ ctx };
        const std::uint64_t request = f.submit(EWindowCommand::create_window, SCreateWindowV1{});
        f.step(1u);
        if (stage) f.step();
        const auto prepared = f.prepared(request);
        TEST_EXPECT(ctx, prepared.borrow.value);
        if (!prepared.borrow.value) return;
        if (stage)
        {
            f.ready(request);
            f.completion_busy = stage == 2u;
            f.step((stage == 1u) ? 1u : 4u);
        }
        f.router.cancel_request(f.client, { f.route, { request } });
        if (!stage) f.release(prepared);
        f.step();
        if (stage)
        {
            TEST_EXPECT(ctx, !f.native.destroyed);
            f.release(prepared);
        }
        f.completion_busy = false;
        f.step();
        TEST_EXPECT(ctx, ((f.terminal_count(request) == 1u) && (f.terminal(request) == EServiceStatus::cancelled) &&
            (f.native.destroyed == 1u) && (f.native.created == 1u) && !SPlatformTestAccess::uses(*f.runtime)));
    }
    SFixture f{ ctx };
    const std::uint64_t request = f.submit(EWindowCommand::create_window, SCreateWindowV1{});
    f.step();
    f.ready(request);
    f.step();
    f.router.cancel_request(f.client, { f.route, { request } });
    f.step();
    TEST_EXPECT(ctx, ((f.terminal_count(request) == 1u) && (f.terminal(request) == EServiceStatus::success) &&
        !f.native.destroyed && (f.accepted_completions == 2u)));
    f.release(f.prepared(request));
    f.step();
    TEST_EXPECT(ctx, (f.native.destroyed == 1u));
}

void pending_shutdown_and_binding(TTestContext& ctx)
{
    for (const bool exposed : { false, true })
    {
        SFixture f{ ctx };
        f.native.delay = !exposed;
        const std::uint64_t request = f.submit(EWindowCommand::create_window, SCreateWindowV1{});
        f.step();
        const auto prepared = f.prepared(request);
        TEST_EXPECT(ctx, ((prepared.borrow.value != 0u) == exposed));
        modules::SInvocation event;
        event.event = modules::EExecutionEvent::prepare_shutdown;
        event.notification.preparation = 91u;
        event.notification.aggregate = 92u;
        f.invoke(event, f.progress);
        event.event = modules::EExecutionEvent::membership_settled;
        f.invoke(event, f.progress);
        f.step();
        TEST_EXPECT(ctx, ((f.terminal(request) == EServiceStatus::closing) && (f.terminal_count(request) == 1u)));
        if (exposed)
        {
            TEST_EXPECT(ctx, (!f.native.destroyed && (f.progress.disposition == modules::EPreparationDisposition::pending)));
            f.clock.time += 5000000000u;
            f.step();
            TEST_EXPECT(ctx, (!f.native.destroyed && !f.progress.work_complete));
            f.release(prepared);
            f.step();
        }
        TEST_EXPECT(ctx, ((f.progress.disposition == modules::EPreparationDisposition::complete) &&
            (f.native.destroyed == 1u) && !f.progress.native_source.generation));
    }
    SFixture f{ ctx };
    const std::uint64_t request = f.submit(EWindowCommand::create_window, SCreateWindowV1{});
    f.step();
    const auto prepared = f.prepared(request);
    f.stop_when_binding = true;
    f.ready(request);
    f.step();
    TEST_EXPECT(ctx, ((f.terminal(request) == EServiceStatus::closing) && (f.terminal_count(request) == 1u) &&
        !f.native.destroyed && f.progress.stop_requested));
    f.release(prepared);
    f.step();
    TEST_EXPECT(ctx, (f.native.destroyed == 1u));
}

void delayed_dispatch_retry(TTestContext& ctx)
{
    modules::CHostRestrictionPublication changing;
    modules::SHostRestrictionSnapshot sample;
    sample.generation = 1u;
    TEST_EXPECT(ctx, changing.publish(sample));
    SFixture f{ ctx };
    f.execution.restriction = changing.reader();
    f.native.delay = true;
    const std::uint64_t request = f.submit(EWindowCommand::create_window, SCreateWindowV1{});
    f.step();
    const std::uint64_t generation = f.progress.native_source.generation;
    f.native.retry_after_dispatch = &changing;
    f.native.confirm = true;
    f.step();
    TEST_EXPECT(ctx, (f.progress.work_pending && (f.progress.native_source.generation == generation) &&
        !f.prepared(request).borrow.value));
    f.clock.changing = nullptr;
    f.step();
    TEST_EXPECT(ctx, (f.prepared(request).borrow.value && (f.progress.native_source.generation == generation) &&
        (f.native.created == 1u)));
    f.release(f.prepared(request));
}

void restriction_retry_and_source_loss(TTestContext& ctx)
{
    modules::CHostRestrictionPublication changing;
    modules::SHostRestrictionSnapshot sample;
    sample.generation = 1u;
    TEST_EXPECT(ctx, changing.publish(sample));
    SFixture f{ ctx };
    f.execution.restriction = changing.reader();
    f.native.retry_after_create = &changing;
    const std::uint64_t request = f.submit(EWindowCommand::create_window, SCreateWindowV1{});
    f.step();
    TEST_EXPECT(ctx, ((f.native.created == 1u) && !f.native.dispatches && !f.prepared(request).borrow.value &&
        f.progress.work_pending));
    f.clock.changing = nullptr;
    f.step();
    const auto prepared = f.prepared(request);
    TEST_EXPECT(ctx, ((f.native.created == 1u) && prepared.borrow.value && f.progress.native_source.generation));
    if (!prepared.borrow.value) return;
    f.expect_failure = true;
    f.fault(f.progress.native_source.generation);
    TEST_EXPECT(ctx, (f.callback_failed && f.runtime->failed() && !f.progress.native_source.generation &&
        !f.native.destroyed));
    f.step();
    SWindowSnapshot snapshot;
    const auto& view = *static_cast<const SWindowViewV1*>(prepared.view.descriptor);
    TEST_EXPECT(ctx, ((view.state->read(snapshot) == EWindowRead::failed) && (snapshot.failure == 17u) &&
        (snapshot.phase == EWindowPhase::closing) && !f.native.destroyed));
    f.release(prepared);
    f.step();
    TEST_EXPECT(ctx, ((f.native.destroyed == 1u) && !f.progress.native_source.generation));
}

void deadlines_and_partial_failure(TTestContext& ctx)
{
    {
        SFixture f{ ctx };
        f.native.fail_create = true;
        const auto failed = f.submit(EWindowCommand::create_window, SCreateWindowV1{});
        f.step(); f.step();
        TEST_EXPECT(ctx, ((f.terminal(failed) == EServiceStatus::native_failure) && !f.prepared(failed).borrow.value));
        TEST_EXPECT(ctx, ((f.native.created == 1u) && (f.native.destroyed == 1u)));
    }
    {
        SFixture f{ ctx };
        const auto acquisition = f.submit(EWindowCommand::create_window, SCreateWindowV1{});
        f.step();
        const auto prepared = f.prepared(acquisition);
        if (!prepared.view.descriptor)
        {
            TEST_EXPECT(ctx, false);
            return;
        }
        const auto window = static_cast<const SWindowViewV1*>(prepared.view.descriptor)->window;
        const auto registration = f.registration(prepared);
        f.clock.time += 5000000000u;
        const auto late = f.submit(EWindowCommand::window_ready, SWindowReady{ window, prepared.borrow, registration.registration });
        f.step();
        TEST_EXPECT(ctx, ((f.terminal(acquisition) == EServiceStatus::timed_out) && (f.terminal(late) == EServiceStatus::closing)));
        TEST_EXPECT(ctx, (!f.native.destroyed && (platform::runtime::SPlatformTestAccess::uses(*f.runtime) == 1u)));
    }
    {
        SFixture f{ ctx };
        const auto acquisition = f.submit(EWindowCommand::create_window, SCreateWindowV1{});
        f.step();
        f.ready(acquisition);
        f.completion_busy = true;
        f.step();
        f.clock.time += 9000000000u;
        f.runtime->native_close();
        f.step();
        f.completion_busy = false;
        f.step();
        TEST_EXPECT(ctx, ((f.terminal(acquisition) == EServiceStatus::success) && (f.native.created == 1u)));
    }
}

void controller_departure_and_cancel(TTestContext& ctx)
{
    {
        SFixture f{ ctx };
        const auto acquisition = f.submit(EWindowCommand::create_window, SCreateWindowV1{});
        f.step();
        f.ready(acquisition); f.step();
        f.client.phase = host::EClientPhase::stopped;
        f.client.incoming_drained = f.client.terminal_before_drain = true;
        f.router.retire_client(f.client);
        f.step(); f.step();
        TEST_EXPECT(ctx, (!f.native.destroyed && (platform::runtime::SPlatformTestAccess::uses(*f.runtime) == 1u)));
        const auto prepared = f.prepared(acquisition);
        SWindowSnapshot snapshot;
        TEST_EXPECT(ctx, (prepared.view.descriptor && (static_cast<const SWindowViewV1*>(prepared.view.descriptor)->state->read(snapshot) == EWindowRead::success)));
        TEST_EXPECT(ctx, (snapshot.phase == EWindowPhase::closing));
    }
    {
        SFixture f{ ctx };
        const auto acquisition = f.submit(EWindowCommand::create_window, SCreateWindowV1{});
        f.step();
        const auto prepared = f.prepared(acquisition);
        f.router.cancel_request(f.client, { f.route, { acquisition } });
        f.step();
        TEST_EXPECT(ctx, ((f.terminal(acquisition) == EServiceStatus::cancelled) && !f.native.destroyed));
        f.release(prepared); f.step(); f.step();
        TEST_EXPECT(ctx, (f.native.destroyed == 1u));
    }
}

void shared_slice_and_loss(TTestContext& ctx)
{
    SFixture f{ ctx };
    const auto acquisition = f.submit(EWindowCommand::create_window, SCreateWindowV1{});
    f.step();
    f.ready(acquisition); f.step();
    const auto prepared = f.prepared(acquisition);
    if (!prepared.view.descriptor)
    {
        TEST_EXPECT(ctx, false);
        return;
    }
    const auto window = static_cast<const SWindowViewV1*>(prepared.view.descriptor)->window;
    f.native.dispatch_cost = 2000000u;
    const auto close = f.submit(EWindowCommand::request_close, SWindowRequest{ window });
    platform::runtime::SPlatformTestAccess::native_first(*f.runtime);
    f.step(1u); // Native-first slice consumes the available time.
    TEST_EXPECT(ctx, ((platform::runtime::SPlatformTestAccess::pending_commands(*f.runtime) == 1u) &&
        (f.terminal(close) == EServiceStatus::unavailable)));
    f.step(1u); // Alternation lets the retained command run before the next native batch.
    TEST_EXPECT(ctx, ((platform::runtime::SPlatformTestAccess::pending_commands(*f.runtime) == 0u) &&
        (f.terminal(close) == EServiceStatus::success)));
    f.runtime->native_failure(1400u); // Unexpected established HWND loss.
    SWindowSnapshot snapshot;
    TEST_EXPECT(ctx, (static_cast<const SWindowViewV1*>(prepared.view.descriptor)->state->read(snapshot) == EWindowRead::failed));
    TEST_EXPECT(ctx, ((snapshot.phase == EWindowPhase::closing) && (snapshot.failure == 1400u)));
    f.step();
    TEST_EXPECT(ctx, (!f.native.destroyed && (platform::runtime::SPlatformTestAccess::uses(*f.runtime) == 1u)));
}

void command_slice_and_failure_retention(TTestContext& ctx)
{
    {
        SFixture f{ ctx };
        const auto first = f.submit(EWindowCommand::create_window, SCreateWindowV1{});
        f.step();
        const auto prepared = f.prepared(first);
        if (!prepared.view.descriptor)
        {
            TEST_EXPECT(ctx, false);
            return;
        }
        const auto window = static_cast<const SWindowViewV1*>(prepared.view.descriptor)->window;
        const auto second = f.submit(EWindowCommand::acquire_window, SAcquireWindowV1{ window });
        f.step();
        f.ready(first); f.ready(second);
        f.binding_cost = 2000000u;
        f.step(1u); // Binding is submitted asynchronously; the next invocation receives its outcome.
        TEST_EXPECT(ctx, ((f.terminal(first) == EServiceStatus::unavailable) &&
            (f.terminal(second) == EServiceStatus::unavailable)));
        f.step();
        TEST_EXPECT(ctx, ((f.terminal(first) == EServiceStatus::success) &&
            (f.terminal(second) == EServiceStatus::success)));
    }
    {
        SFixture f{ ctx };
        const auto acquisition = f.submit(EWindowCommand::create_window, SCreateWindowV1{});
        f.step(); f.ready(acquisition); f.step();
        const auto prepared = f.prepared(acquisition);
        f.expect_failure = true;
        f.clock.failed = true;
        f.step();
        TEST_EXPECT(ctx, (f.callback_failed && f.runtime->failed() && !f.runtime->stopped() && !f.native.destroyed));
        TEST_EXPECT(ctx, (platform::runtime::SPlatformTestAccess::uses(*f.runtime) == 1u));
        f.clock.failed = false; // Restore the deterministic clock for explicit test cleanup.
        f.release(prepared);
    }
    {
        SFixture f{ ctx };
        const auto acquisition = f.submit(EWindowCommand::create_window, SCreateWindowV1{});
        f.step(); f.ready(acquisition); f.step();
        const auto prepared = f.prepared(acquisition);
        f.expect_failure = true;
        f.native.fail_destroy = true;
        f.native.pending_events = true;
        f.release(prepared); f.step(); f.step();
        TEST_EXPECT(ctx, (f.callback_failed && f.runtime->failed() && !f.runtime->stopped() && !f.native.destroyed &&
            (platform::runtime::SPlatformTestAccess::uses(*f.runtime) == 0u)));
        TEST_EXPECT(ctx, (!f.progress.work_pending && !f.progress.native_source.generation));
        f.native.fail_destroy = false;
        platform::runtime::SPlatformTestAccess::permit_test_cleanup_retry(*f.runtime);
    }
}

void native_progress(TTestContext& ctx)
{
    SFixture f{ ctx };
    f.step();
    TEST_EXPECT(ctx, (!f.progress.work_pending && !f.progress.native_source.generation));
    const std::uint64_t acquisition = f.submit(EWindowCommand::create_window, SCreateWindowV1{});
    f.step();
    f.ready(acquisition);
    f.step();
    TEST_EXPECT(ctx, (!f.progress.work_pending && f.progress.native_source.generation));
    const platform::threading::SOwnerWaitSource source = f.progress.native_source;
    TEST_EXPECT(ctx, (source.validate() == platform::threading::EWaitError::none));
    f.native.pending_events = true;
    f.step();
    TEST_EXPECT(ctx, (f.progress.work_pending && (f.progress.native_source.generation == source.generation)));
    f.native.pending_events = false;
    f.step();
    TEST_EXPECT(ctx, (!f.progress.work_pending && f.progress.native_source.generation));
    modules::SExecutionProgress stopping;
    modules::SInvocation stop;
    stop.event = modules::EExecutionEvent::stop;
    TEST_EXPECT(ctx, f.restrictions.begin_invocation(f.provider.instance, true));
    f.invoke(stop, stopping);
    TEST_EXPECT(ctx, f.restrictions.end_invocation());
    TEST_EXPECT(ctx, (stopping.native_source.generation && stopping.work_pending));
    f.release(f.prepared(acquisition));
    f.step();
    f.step();
    TEST_EXPECT(ctx, (!f.progress.work_pending && !f.progress.native_source.generation));
}

void notification_pressure(TTestContext& ctx)
{
    SFixture f{ ctx };
    const auto acquisition = f.submit(EWindowCommand::create_window, SCreateWindowV1{});
    f.step(); f.ready(acquisition); f.step();
    const auto prepared = f.prepared(acquisition);
    if (!prepared.view.descriptor)
    {
        TEST_EXPECT(ctx, false);
        return;
    }
    const auto& view = *static_cast<const SWindowViewV1*>(prepared.view.descriptor);
    const auto registration = f.registration(prepared);
    registration.reader.clear_pending();
    // The fixed ordinary ring is full while the separate notification remains live.
    f.client.discard(f.client.pending());
    constexpr std::uint32_t k_pressure_capacity = host::k_module_pod_capacity;
    const threading::CErasedPodMsg filler = threading::make_pod_message(-1, ServiceReply{});
    for (std::uint32_t count = 0u; count < k_pressure_capacity; ++count)
    {
        TEST_EXPECT(ctx, f.client.post(filler));
    }
    TEST_EXPECT(ctx, !f.client.post(filler));
    f.runtime->native_close();
    SWindowSnapshot snapshot;
    TEST_EXPECT(ctx, (registration.reader.pending() && (view.state->read(snapshot) == EWindowRead::success) &&
        (snapshot.phase == EWindowPhase::close_pending)));
    registration.reader.clear_pending();
    TEST_EXPECT(ctx, ((view.state->read(snapshot) == EWindowRead::success) && (snapshot.close_request == 1u)));
    f.router.release_borrow(f.client, { f.route, prepared.borrow });
    f.step();
    TEST_EXPECT(ctx, (!f.native.destroyed && !f.router.provider_borrows_retired(f.provider)));
    f.client.discard(f.client.pending());
    f.router.quiesce_borrow(f.client, { f.route, prepared.borrow });
    f.step(); f.step();
    TEST_EXPECT(ctx, ((f.native.destroyed == 1u) && f.router.provider_borrows_retired(f.provider)));
}

void unsupported_completions_under_pressure(TTestContext& ctx)
{
    SFixture f{ ctx };
    f.completion_busy = true;
    const auto first = f.submit(static_cast<EWindowCommand>(65535u));
    const auto second = f.submit(static_cast<EWindowCommand>(65535u));
    f.step();
    TEST_EXPECT(ctx, ((f.client.pending() == 2u) && (f.client.reserved_replies == 2u)));
    modules::SExecutionProgress progress;
    modules::SInvocation stop;
    stop.event = modules::EExecutionEvent::stop;
    f.invoke(stop, progress);
    TEST_EXPECT(ctx, (!f.runtime->stopped() && !progress.work_complete));
    f.step();
    TEST_EXPECT(ctx, ((f.client.pending() == 2u) && (f.client.reserved_replies == 2u) && !f.runtime->stopped()));
    f.completion_busy = false;
    f.step();
    TEST_EXPECT(ctx, ((f.client.pending() == 4u) && !f.client.reserved_replies && f.runtime->stopped()));
    TEST_EXPECT(ctx, ((f.terminal(first) == EServiceStatus::unsupported) && (f.terminal(second) == EServiceStatus::unsupported)));
    TEST_EXPECT(ctx, !f.native.created);
}

#if MV_PLATFORM_WINDOWS

//==============================================================================
//  Native window driver
//==============================================================================

struct SNativeDriver
{
    SFixture* fixture{ nullptr };
    HWND window{ nullptr };
    bool continuous{ false };
    std::atomic<unsigned> finished{ 0u }, fallback{ 0u }, moved{ 0u };
    static std::uint32_t MV_STD_ABI_CALL run(void* const context) noexcept
    {
        auto& driver = *static_cast<SNativeDriver*>(context);
        const auto start = GetTickCount64();
        while (!driver.fixture->native_modes.load() && ((GetTickCount64() - start) < 3000u))
        {
            Sleep(1u);
        }
        if (!driver.fixture->native_modes.load())
        {
            driver.fallback.store(1u);
            (void)PostMessageW(driver.window, WM_CANCELMODE, 0u, 0);
            driver.finished.store(1u);
            return 1u;
        }
        //  Keep a real native modal frame stationary long enough for timer-only
        //  opportunities, then optionally feed continuous pointer movement.
        Sleep(150u);
        if (driver.continuous)
        {
            for (unsigned index = 0u; index < 20u; ++index)
            {
                INPUT input{};
                input.type = INPUT_MOUSE;
                input.mi.dx = (index < 10u) ? 2 : -2;
                input.mi.dy = (index < 10u) ? 1 : -1;
                input.mi.dwFlags = MOUSEEVENTF_MOVE;
                if (SendInput(1u, &input, sizeof(input)) == 1u)
                {
                    driver.moved.fetch_add(1u);
                }
                Sleep(10u);
            }
        }
        driver.fixture->cancel_requested.store(1u);
        const auto stopping = GetTickCount64();
        while (!driver.finished.load() && ((GetTickCount64() - stopping) < 2000u))
        {
            Sleep(1u);
        }
        if (!driver.finished.load())
        {
            driver.fallback.store(1u);
            (void)PostMessageW(driver.window, WM_KEYDOWN, VK_ESCAPE, 0);
            (void)PostMessageW(driver.window, WM_LBUTTONUP, 0u, 0);
        }
        return 0u;
    }
};

static bool native_loss_dispatch(platform::native::SWindow& window, const std::uint64_t budget) noexcept
{
    if (!SNative::current->native_loss_requested)
    {
        return platform::native::window_adapter().dispatch(window, budget);
    }
    return DestroyWindow(reinterpret_cast<HWND>(window.handle)) != FALSE;
}

void actual_native_window(TTestContext& ctx, const unsigned scenario)
{
    auto adapter = platform::native::window_adapter();
    if (scenario == 4u)
    {
        adapter.dispatch = &native_loss_dispatch;
    }
    SFixture f{ ctx, adapter };
    f.clock.realtime = true;
    SCreateWindowV1 create;
    if (scenario == 6u) create.mode = EWindowMode::fullscreen_windowed;
    const auto acquisition = f.submit(EWindowCommand::create_window, create);
    f.step();
    const auto prepared = f.prepared(acquisition);
    TEST_EXPECT(ctx, (prepared.view.descriptor != nullptr));
    if (!prepared.view.descriptor) return;
    const auto& view = *static_cast<const SWindowViewV1*>(prepared.view.descriptor);
    const auto handle = reinterpret_cast<HWND>(view.native_window);
    TEST_EXPECT(ctx, (view.is_valid() && IsWindow(handle) &&
        AreDpiAwarenessContextsEqual(GetWindowDpiAwarenessContext(handle), DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)));
    RECT client{}, outer{};
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    TEST_EXPECT(ctx, (GetClientRect(handle, &client) && GetWindowRect(handle, &outer) &&
        GetMonitorInfoW(MonitorFromWindow(handle, MONITOR_DEFAULTTONEAREST), &monitor)));
    SWindowSnapshot snapshot;
    TEST_EXPECT(ctx, (view.state->read(snapshot) == EWindowRead::success));
    TEST_EXPECT(ctx, ((snapshot.pixel_width == static_cast<unsigned>(client.right)) && (snapshot.pixel_height == static_cast<unsigned>(client.bottom))));
    TEST_EXPECT(ctx, (snapshot.drawable() && snapshot.origin_valid && (snapshot.dpi_source == EDpiSource::window) &&
        (snapshot.dpi == GetDpiForWindow(handle)) && (view.creation.requested == create.mode) &&
        (snapshot.mode == view.creation.established)));
    if (scenario == 6u)
    {
        TEST_EXPECT(ctx, (!view.creation.fallback && (snapshot.mode == EWindowMode::fullscreen_windowed) &&
            EqualRect(&outer, &monitor.rcMonitor)));
    }
    else
    {
        TEST_EXPECT(ctx, ((snapshot.logical_width <= 1280u) && (snapshot.logical_height <= 720u) &&
            (outer.left >= monitor.rcWork.left) && (outer.top >= monitor.rcWork.top) &&
            (outer.right <= monitor.rcWork.right) && (outer.bottom <= monitor.rcWork.bottom)));
    }
    f.ready(acquisition);
    f.step();
    TEST_EXPECT(ctx, (f.terminal(acquisition) == EServiceStatus::success));
    if (scenario == 4u)
    {
        f.native.native_loss_requested = true;
        f.step();
        TEST_EXPECT(ctx, (!IsWindow(handle) && (view.state->read(snapshot) == EWindowRead::failed) && (snapshot.phase == EWindowPhase::closing)));
        TEST_EXPECT(ctx, (platform::runtime::SPlatformTestAccess::uses(*f.runtime) == 1u));
        f.release(prepared);
        return;
    }
    if (scenario == 6u)
    {
        const std::uint64_t before = snapshot.presentation_revision;
        (void)ShowWindow(handle, SW_MINIMIZE);
        TEST_EXPECT(ctx, ((view.state->read(snapshot) == EWindowRead::success) && !snapshot.drawable() &&
            (snapshot.visibility == EVisibility::minimised) && (snapshot.pixel_width == static_cast<unsigned>(client.right))));
        (void)ShowWindow(handle, SW_RESTORE);
        TEST_EXPECT(ctx, ((view.state->read(snapshot) == EWindowRead::success) && snapshot.drawable() &&
            (snapshot.presentation_revision >= (before + 2u)) && (snapshot.pixel_width == static_cast<unsigned>(client.right))));
    }
    else if (scenario == 5u)
    {
        //  Windowless records share the subscribed queue and must be consumed.
        constexpr UINT thread_message = WM_APP + 171u;
        for (unsigned index = 0u; index < 129u; ++index)
        {
            TEST_EXPECT(ctx, PostThreadMessageW(GetCurrentThreadId(), thread_message, 0u, 0));
        }
        PostQuitMessage(0);
        f.step();
        TEST_EXPECT(ctx, (f.progress.work_pending && f.progress.native_source.generation));
        for (unsigned index = 0u; (index < 16u) && !f.progress.stop_requested; ++index)
        {
            f.step();
        }
        TEST_EXPECT(ctx, f.progress.stop_requested);
        f.step();
        TEST_EXPECT(ctx, f.progress.stop_requested); //  Stop survives consumption.
        MSG pending{};
        TEST_EXPECT(ctx, !PeekMessageW(&pending, nullptr, thread_message, thread_message, PM_NOREMOVE));
        TEST_EXPECT(ctx, !PeekMessageW(&pending, nullptr, WM_QUIT, WM_QUIT, PM_NOREMOVE));
    }
    else if (scenario == 0u)
    {
        (void)PostMessageW(handle, WM_CLOSE, 0u, 0);
        f.step();
        TEST_EXPECT(ctx, ((view.state->read(snapshot) == EWindowRead::success) && (snapshot.phase == EWindowPhase::close_pending)));
        (void)f.submit(EWindowCommand::answer_close, SAnswerClose{ view.window, snapshot.close_request, 0u, 0u });
        f.step();
        TEST_EXPECT(ctx, (IsWindow(handle) && (view.state->read(snapshot) == EWindowRead::success) && (snapshot.phase == EWindowPhase::open)));
        (void)PostMessageW(handle, WM_CLOSE, 0u, 0);
        f.step();
        TEST_EXPECT(ctx, ((view.state->read(snapshot) == EWindowRead::success) && (snapshot.close_request == 2u)));
        (void)f.submit(EWindowCommand::answer_close, SAnswerClose{ view.window, snapshot.close_request, 1u, 0u });
        f.step();
    }
    else
    {
        SNativeDriver driver;
        driver.fixture = &f;
        driver.window = handle;
        driver.continuous = scenario == 2u;
        platform::threading::CThread thread;
        TEST_EXPECT(ctx, thread.create(&SNativeDriver::run, &driver));
        //  Use the system-menu Move command. The HTCAPTION variant assumes a
        //  physically held left button and can return without entering a loop.
        const WPARAM command = (scenario == 3u) ? SC_KEYMENU : ((scenario == 2u) ? (SC_SIZE + WMSZ_BOTTOMRIGHT) : SC_MOVE);
        TEST_EXPECT(ctx, PostMessageW(handle, WM_SYSCOMMAND, command, ((scenario == 3u) ? VK_SPACE : 0)));
        const auto start = GetTickCount64();
        while (!f.cancel_requested.load() && ((GetTickCount64() - start) < 4000u))
        {
            f.step();
            if (!f.cancel_requested.load()) Sleep(1u);
        }
        driver.finished.store(1u);
        TEST_EXPECT(ctx, thread.join_and_close());
        std::printf("Platform native scenario %u: modes=%u fallback=%u maintenance=%u moved=%u\n", scenario,
            f.native_modes.load(), driver.fallback.load(), f.maintenance_calls.load(), driver.moved.load());
        TEST_EXPECT(ctx, (f.native_modes.load() && !driver.fallback.load() && (f.maintenance_calls.load() >= 5u)));
        if (driver.continuous)
        {
            TEST_EXPECT(ctx, (driver.moved.load() == 20u));
        }
        TEST_EXPECT(ctx, !f.restrictions.active());
    }
    TEST_EXPECT(ctx, IsWindow(handle)); // Live use still owns native dependencies.
    f.release(prepared);
    f.step(); f.step();
    TEST_EXPECT(ctx, !IsWindow(handle));
}
#endif

}   //  namespace




void run_platform_preparation_test(tests::TTestContext& ctx)
{
    preparation_with_live_window(ctx);
}

void run_platform_window_tests(tests::TTestContext& ctx)
{
    rendering_window_session(ctx);
    availability_startup_and_replacement(ctx);
    availability_capacity_and_authentication(ctx);
    availability_cancel_and_provider_retirement(ctx);
    availability_notification_failure(ctx);
    availability_exhaustion(ctx);
    window_publication_limits(ctx);
    filtered_observations(ctx);
    window_interests(ctx);
    coherent_state_and_close(ctx);
    preparation_with_live_window(ctx);
    facade_output_pressure(ctx);
    fifo_capacity_and_late_ready(ctx);
    asynchronous_establishment(ctx);
    preparation_failures(ctx);
    cancellation_boundaries(ctx);
    pending_shutdown_and_binding(ctx);
    delayed_dispatch_retry(ctx);
    restriction_retry_and_source_loss(ctx);
    deadlines_and_partial_failure(ctx);
    controller_departure_and_cancel(ctx);
    shared_slice_and_loss(ctx);
    command_slice_and_failure_retention(ctx);
    native_progress(ctx);
    notification_pressure(ctx);
    unsupported_completions_under_pressure(ctx);
}

int run_platform_window_focused()
{
    tests::TTestContext ctx;
    run_platform_window_tests(ctx);
    return ctx.report("PlatformWindow");
}

int run_platform_device_window_focused(const bool loss)
{
    tests::TTestContext ctx;
    rendering_device_window_sessions(ctx, (loss ? 6u : 0u), (loss ? 9u : 6u));
#if MV_PLATFORM_LINUX
    if (!loss)
    {
        rendering_device_window_sessions(ctx, 21u, 44u);
    }
#endif
    return ctx.report("PlatformDeviceWindow");
}

void run_platform_pipeline_cases(tests::TTestContext& ctx, const unsigned scenario)
{
    const tests::TMemoryContextScope scope{ test_environment::executable_memory_context() };
    rendering_device_window_sessions(ctx, (20u + scenario), (21u + scenario), true);
}

int run_platform_device_reuse_focused(const unsigned group)
{
    tests::TTestContext ctx;
    const unsigned first = 9u + (group * 3u);
    rendering_device_window_sessions(ctx, first, (first + 3u));
    return ctx.report("PlatformDeviceWindow");
}

int run_platform_native_tests()
{
#if MV_PLATFORM_WINDOWS
    tests::TTestContext ctx;
    for (unsigned scenario = 0u; scenario < 7u; ++scenario)
    {
        actual_native_window(ctx, scenario);
    }
    return ctx.report("PlatformNative");
#else
    return 2;
#endif
}
