
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    execution.hpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    23 Nov 26
//
//  Module-owned Input Host acceptance state, driven by common invocations.

#pragma once

#include "tests/input_host/source_execution.hpp"
#include "tests/host_pump/report_execution.hpp"
#include "tests/input_host/borrow_execution.hpp"
#include "tests/input_host/rendering_fixture.hpp"
#include "tests/input_host/control.hpp"
#include "tests/input_host/schema.hpp"
#include "tests/support/input_schema.hpp"
#include "tests/environment/test_paths.hpp"
#include "framework/module/module_messages.hpp"
#include "framework/platform/input_reader.hpp"
#include "framework/platform/controllers.hpp"
#include "containers/TInstance.hpp"
#include "debug/macros.hpp"

namespace input_host
{

class CInputExecution
{
public:
    explicit CInputExecution(const modules::SExecutionContext& context, const bool secondary = false) noexcept;
    [[nodiscard]] modules::EExecutionStatus handle(const modules::SInvocation& invocation, modules::SExecutionProgress& progress) noexcept;
    [[nodiscard]] bool complete() const noexcept;

private:
    friend struct SInputExecutionTestAccess;
    using SRoute = services::SServiceRoute;
    using EStatus = services::EServiceStatus;
    using ECommand = platform::input::ECommand;
    using SInstallation = platform::input::SInstallationToken;
    struct SReadTrace
    {
        std::uint64_t provider{}, connection{}, generation{}, sequence{}, read{}, applied{};
        std::uint32_t stream{}, outcome{};
    };

    struct SPipe
    {
        TInstance<platform::input::CInputReader> reader;
        const platform::input::SInputEndpointV4* view{};
        platform::input::SBoundaryReady boundary;
        platform::input::SInputEvent retained;
        SReadTrace retained_trace;
        services::ServiceRequest boundary_request;
        std::uint64_t pending{}, applied{}, cancellations{}, stale{}, last_sequence{};
        float values[256][2]{};
        bool has_retained{}, drained{}, boundary_prepared{}, boundary_acknowledged{};
    };

    struct SWindow
    {
        std::uint64_t begin{}, end{}, offered{}, admitted{}, late_max{};
        std::uint64_t wait_begin{}, wait_end{}, round_begin{}, round_end{};
        std::uint32_t rate{}, controllers{};
        std::uint64_t expected[k_pipe_count]{}, awake_begin{}, awake_end{};
    };

    enum class EStage { setup, exercise, scenario, freeze, report, cleanup, secondary_notify, secondary_wait, self_stop, done };

    enum class ESetup
    {
        load, input_route, window_route, control_route, control_acquire, desktop_install, controller_install,
        window_acquire, window_notification, window_ready, catalogue_acquire, catalogue_notification,
        catalogue_ready, pipe_acquire, pipe_notification, pipe_ready, active,
        availability_rendering, availability_window, controller_backend
    };

    enum class ECleanup { pipes, source, secondary_barrier, configurations, borrows, routes, unload, finished };

    enum class EOperation { none, module, open, command, close, self_stop };

    struct SOperation
    {
        EOperation kind{ EOperation::none };
        threading::CErasedOwnerMsg owner;
        threading::CErasedPodMsg pod;
        services::ServiceRequest request;
        services::ServiceReply result;
        services::OpenServiceResult opened;
        module_ids::id_type module{};
        EStatus expected{ EStatus::success };
        platform::threading::CWaitDeadline deadline;
        bool sent{}, acknowledged{}, done{};
    };

    static bool option(const char* const name, const char* const expected) noexcept;
    bool receive(const threading::CErasedPodMsg& message) noexcept;
    void service() noexcept;
    void advance_setup() noexcept;
    void availability_setup() noexcept;
    void availability_exercise() noexcept;
    bool read_availability() noexcept;
    void advance_exercise() noexcept;
    void advance_scenario() noexcept;
    void source_cleanup() noexcept;
    void acquisition_cleanup() noexcept;
    void history_freshness() noexcept;
    void ingress_loss() noexcept;
    void work_pressure() noexcept;
    void shutdown_blocked() noexcept;
    void load() noexcept;
    void pressure() noexcept;
    void transitions() noexcept;
    void second_consumer() noexcept;
    void advance_secondary() noexcept;
    void native_pass() noexcept;
    void evdev_setup() noexcept;
    void evdev_pass() noexcept;
    void evdev_delivery() noexcept;
    void evdev_observe() noexcept;
    void evdev_commands() noexcept;
    void evdev_aggregate() noexcept;
    void evdev_record(const unsigned pipe, const platform::input::SInputEvent& event) noexcept;
    void evdev_refresh(const unsigned pipe) noexcept;
    void evdev_summary(const unsigned pipe) noexcept;
    void evdev_status(const bool closing) noexcept;
    void x11_pass() noexcept;
    void x11_record(const platform::input::SInputEvent& event) noexcept;
    void next_scenario(const unsigned step) noexcept;
    void advance_cleanup() noexcept;
    void advance_report() noexcept;
    bool write_report();
    bool active() const noexcept;
    bool feed(SFeed frame) noexcept;
    void close_reader(const unsigned index) noexcept;
    void close_all() noexcept;
    void begin_cleanup() noexcept;
    void next_setup(const ESetup stage) noexcept;
    void next_stage(const EStage stage) noexcept;
    void arm_stage(const std::uint64_t milliseconds = 10000u) noexcept;
    void poll() noexcept;
    void fail(const bool unsafe = false) noexcept;
    void deadline_expired() noexcept;
    bool begin_module(const modules::EModuleAction action, const module_ids::id_type module) noexcept;
    bool begin_open(const services::SServiceContract contract) noexcept;
    bool begin_command(const SRoute route, const std::uint16_t opcode, const void* const payload,
        const std::uint16_t size, const EStatus expected = EStatus::success) noexcept;
    template<class T> bool command(const ECommand opcode, const T& payload, const EStatus expected = EStatus::success) noexcept
    {
        return begin_command(input_route, static_cast<std::uint16_t>(opcode), &payload, sizeof(payload), expected);
    }
    bool begin_acquire(const unsigned index, const SRoute route, const std::uint16_t opcode,
        const void* const payload, const std::uint16_t size, const EStatus expected = EStatus::success) noexcept;
    void publish_operation() noexcept;
    bool publication_pending() const noexcept;
    void clear_operation() noexcept;
    void capture_installation() noexcept;

    const modules::CCommunication communication;
    modules::SModuleInstance module_instances[module_ids::k_count]{};
    const modules::SModuleInstance instance;
    const services::SClientToken endpoint;
    CSourceExecution source;
    CBorrowExecution borrows;
    CRenderingFixture rendering_fixture;
    pump_tests::CReportExecution display_report;
    platform::system::CPerfCountConversion conversion;
    SOperation operation;
    SRoute input_route, window_route, control_route;
    modules::SModuleInstance window_provider;
    SShared* shared{};
    services::SServiceBorrow control_borrow;
    platform::windows::SWindowToken window;
    std::uintptr_t native_window{};

    struct SX11
    {
        const platform::windows::CWindowPublication* publication{};
        std::uint64_t grant{}, generation{}, previous_window{}, previous_connection{}, passes{}, last_time_ns{}, press_sequence{}, release_sequence{};
        unsigned cycle{}, keys{}, text{}, buttons{}, wheel{}, outside{}, edits{};
        float horizontal{}, vertical{};
        bool desktop{}, injected{}, physical{}, fullscreen{}, refresh_overlap{};
    } x11;

    struct SPad
    {
        std::uint64_t device{}, records{}, generation{}, cancellations{}, ingress_loss{}, action_loss{};
        std::uint64_t domain{}, epoch{}, time{}, receipt{}, stable_since{};
        unsigned vendor{}, product{}, buttons{}, pressed{}, released{}, diagonals{}, overlap{}, context{};
        unsigned returned{}, moving{}, negative{}, full{}, both_triggers{}, transitions{};
        float low[6]{}, high[6]{};
        bool identified{}, pending{};
    };

    struct SEvdev
    {
        const platform::input::SControllerCatalogueV1* catalogue{};
        platform::input::SCatalogueSnapshot snapshot;
        SPad pads[k_pipe_count];
        std::uint64_t devices[k_pipe_count]{}, connections[k_pipe_count]{};
        std::uint64_t previous_window{}, previous_desktop{}, desktop_records{}, overlap_records{};
        std::uint64_t display{}, focus_changes{}, transition{}, edges{}, axes{}, omitted{};
        unsigned cycle{}, rounds{}, selected{ 1u }, target{}, control{}, resume{}, focus{}, overlaps{};
        bool enabled{}, delivery{}, observe{}, smoke{}, denied{}, started{}, exit{}, announced{};
    } evdev;

    const platform::windows::SWindowAvailabilityViewV1* availability_view{};
    platform::windows::SWindowAvailabilitySnapshot availability_snapshot;
    SInstallation installations[2];
    SPipe pipes[k_pipe_count];
    TPodVector<SReadTrace> reads;
    SWindow windows[3];
    SWindow* measuring{};
    platform::input::SInputSnapshot report_states[k_pipe_count];
    platform::threading::CWaitDeadline stage_deadline, settle_deadline;
    std::uint64_t next_request{}, next_observation{}, intended{}, wait_requests{}, service_passes{};
    std::uint64_t next_wake{ UINT64_MAX };
    std::uint32_t read_count{}, trace_overflow{}, pause_mask{}, window_count{}, index{}, exercise_step{}, report_index{};
    unsigned source_installation{};
    unsigned scenario_step{}, scenario_count{};
    std::uint64_t scenario_observation{}, scenario_loss{}, scenario_applied{}, scenario_generation{};
    struct SLoad
    {
        std::uint64_t initial[k_pipe_count]{}, expected[k_pipe_count]{};
        std::uint64_t begin{}, end{}, tick{}, pattern{};
        unsigned pass{};
    } load_state;
    platform::threading::CWaitDeadline native_deadline;
    std::uint64_t native_display{};
    bool native_held[3]{};
    EStage stage{ EStage::setup };
    ESetup setup{ ESetup::load };
    ECleanup cleanup{ ECleanup::pipes };
    bool secondary{}, native{}, ordinary{}, stopping{}, cleaning{}, failed{}, unsafe{}, reported{}, passed{};
    bool availability_overlap{}, availability{}, availability_after{}, availability_graphics_first{}, rendering_loaded{}, availability_closed{};
    bool framework_shutdown{}, shutdown_requested{}, freeze_timeout_cleanup{};
    bool reacquiring{};
    bool blocked_shutdown{};
    bool secondary_barrier_released{}, secondary_notified{};
    bool runnable{}, source_active{}, source_captured{}, stage_started{}, settling{}, loaded{}, report_frozen{};
};

}   //  namespace input_host
