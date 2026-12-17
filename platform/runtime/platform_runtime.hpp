
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    platform_runtime.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    04 Nov 26
//
//  Declares the Host-pumped Platform runtime, its native callback interface and
//  the window, borrow and reply state retained until cleanup completes.

#pragma once

#include "runtime/window_record.hpp"
#include "runtime/input_connection.hpp"
#include "runtime/input_configuration.hpp"
#include "runtime/desktop_input.hpp"
#include "runtime/report_capture.hpp"
#include "native/controllers.hpp"
#include "framework/assets/schema_messages.hpp"
#include "containers/TInstance.hpp"
#include "containers/TUnorderedCollection.hpp"
#include "framework/module/module_execution.hpp"
#include "framework/services/provider_client.hpp"
#include "framework/threading/messages/CErasedPodMsg.hpp"

namespace platform::runtime
{

class CPlatformRuntime
{
public:
    CPlatformRuntime(const modules::SExecutionContext& context,
        const native::SWindowAdapter& adapter = native::window_adapter(),
        const platform::threading::SAwakeClock clock = {},
        const native::SControllerAdapter& controllers = native::controller_adapter(),
        const native::SReportAdapter& reports = native::report_adapter()) noexcept;
    [[nodiscard]] modules::EExecutionStatus handle(const modules::SInvocation& invocation,
        modules::SExecutionProgress& progress) noexcept;
    [[nodiscard]] bool initialise() noexcept;
    [[nodiscard]] bool stopped() const noexcept;
    [[nodiscard]] bool failed() const noexcept;

    //  Native adapter callbacks only record state, publish and perform bounded
    //  maintenance. Record erasure and native destruction stay in outer pump.
    [[nodiscard]] windows::SWindowObservation observation() const noexcept { return m_window.snapshot; }
    void native_observation(const windows::SWindowObservation& value) noexcept;
    void invalidate_presentation() noexcept { publish(true); }
    void native_close() noexcept;
    void input_focus(const bool focused) noexcept;
    [[nodiscard]] EInputAdmission input_observation(const input::SConnectionToken token, const SInputObservation& observation) noexcept;
    void input_device(const input::SConnectionToken token, const std::uint64_t instance) noexcept;
    void input_discontinuity(const input::SConnectionToken token) noexcept;
    void controller_arrived(const native::SControllerInfo& info) noexcept;
    void controller_departed(const std::uint64_t native_device) noexcept;
    void controller_backend(const input::EControllerBackend state, const std::uint32_t error = 0u) noexcept;
    void controller_overflow() noexcept;
    void desktop_observation(const SDesktopTransaction& transaction) noexcept;
    void desktop_quiet(const SInputObservation& baseline, const std::uint64_t epoch) noexcept;
    [[nodiscard]] std::uint64_t desktop_epoch() noexcept;
    [[nodiscard]] bool desktop_needs_baseline() const noexcept;
    [[nodiscard]] std::uint64_t desktop_text_epoch() const noexcept;
    [[nodiscard]] bool desktop_text_pending() const noexcept;
    [[nodiscard]] bool desktop_cutover_pending() const noexcept;
    void desktop_failure() noexcept;
    void desktop_discontinuity() noexcept;
    [[nodiscard]] bool desktop_text_enabled() const noexcept;
    void desktop_text_overflow() noexcept;
    [[nodiscard]] bool begin_capture() noexcept;
    void capture_reply(const bool success) noexcept;
    void desktop_capture_lost() noexcept;
    void native_stop() noexcept;
    void native_failure(const std::uint32_t error) noexcept;
    void enter_native_callback() noexcept;
    void leave_native_callback() noexcept;
    void enter_modal(const bool menu) noexcept;
    void leave_modal(const bool menu) noexcept;
    [[nodiscard]] bool maintain_native() noexcept;
    [[nodiscard]] bool acquisition_stopping() const noexcept;
    [[nodiscard]] bool cancelling() const noexcept;

private:
    friend struct SPlatformTestAccess;
    friend struct SPlatformInputTestAccess;
    friend struct SInputAcceptanceAccess;
    struct SCompletion
    {
        services::ServiceReply reply;
        bool live{ false }, terminal{ false };
    };
    [[nodiscard]] std::int32_t reserve(const services::ServiceRequest& command, const bool acquisition) noexcept;
    void complete(const std::int32_t slot, const services::EServiceStatus status) noexcept;
    void flush_completions() noexcept;
    [[nodiscard]] bool command(const services::SDispatchedCommand& command) noexcept;
    void acquire(const services::SDispatchedCommand& command, const bool create, const std::int32_t completion,
        const windows::EWindowMode mode, const std::uint32_t interests) noexcept;
    [[nodiscard]] services::EServiceStatus ready(const services::SDispatchedCommand& command, const windows::SWindowReady& request) noexcept;
    [[nodiscard]] bool message(const ::threading::CErasedPodMsg& message) noexcept;
    void receive(const ::threading::CErasedPodMsg& message) noexcept;
    [[nodiscard]] SWindowUse* find(const services::SServiceBorrow borrow) noexcept;
    [[nodiscard]] bool owns(const SWindowUse& use, const services::SDispatchedCommand& command) const noexcept;
    [[nodiscard]] bool holder(const services::SDispatchedCommand& command, const bool controller) const noexcept;
    void close_use(SWindowUse& use, const services::EServiceStatus status) noexcept;
    [[nodiscard]] bool check_acquisition(SWindowUse& use) noexcept;
    void native_result(const services::EServiceStatus status, const native::EWindowOperation operation) noexcept;
    void window_failure(const SWindowFailure& failure) noexcept;
    void record_failure(const SWindowFailure& failure) noexcept;
    void log_native_duration(const std::uint64_t start, const native::EWindowOperation operation) noexcept;
    void progress_uses() noexcept;
    [[nodiscard]] bool availability_command(const services::SDispatchedCommand& dispatched) noexcept;
    void availability_message(const ::threading::CErasedPodMsg& message) noexcept;
    void availability_changed() noexcept;
    void progress_availability() noexcept;
    [[nodiscard]] bool input_command(const services::SDispatchedCommand& command) noexcept;
    void input_message(const ::threading::CErasedPodMsg& message) noexcept;
    void close_input(CInputConnection& connection, const services::EServiceStatus status) noexcept;
    void progress_inputs() noexcept;
    void progress_mappers(const std::uint64_t budget_ns) noexcept;
    void input_eligibility() noexcept;
    [[nodiscard]] bool capture_authorised() const noexcept;
    void finish_capture(const services::EServiceStatus result) noexcept;
    void release_native_capture() noexcept;
    [[nodiscard]] bool configuration_command(const services::SDispatchedCommand& command, const std::int32_t completion) noexcept;
    void configuration_message(const ::threading::CErasedPodMsg& message) noexcept;
    void progress_configurations(const std::uint64_t budget_ns) noexcept;
    void cancel_configuration(const services::EServiceStatus status) noexcept;
    [[nodiscard]] bool configuration_used(const input::SInstallationToken token) const noexcept;
    [[nodiscard]] CInputConnection* find_input(const input::SConnectionToken token) noexcept;
    void start_controllers() noexcept;
    void progress_controllers(const std::uint64_t budget_ns) noexcept;
    void progress_catalogues() noexcept;
    void catalogue_changed() noexcept;
    [[nodiscard]] bool catalogue_command(const services::SDispatchedCommand& dispatched, const std::int32_t completion) noexcept;
    [[nodiscard]] services::EServiceStatus select_device(const std::uint64_t requested, std::uint64_t& device,
        const CInputConnection* const owner = nullptr) const noexcept;
    [[nodiscard]] services::EServiceStatus assign_device(CInputConnection& connection, const std::uint64_t device) noexcept;
    void publish(const bool invalidate = false) noexcept;
    void close_window(const std::uint32_t failure = 0u) noexcept;
    void progress_window() noexcept;
    void service_async(const std::uint64_t time_budget_ns, modules::SExecutionProgress& progress) noexcept;
    void begin_stop(modules::SExecutionProgress& progress) noexcept;
    [[nodiscard]] bool local_resources_settled() const noexcept;
    void progress(modules::SExecutionProgress& progress) noexcept;
    [[nodiscard]] modules::SRestrictionScope enter_native(const std::uint32_t reason) noexcept;
    void leave_native(const modules::SRestrictionScope scope) noexcept;

    const modules::SExecutionContext m_context;
    const modules::CCommunication m_communication;
    services::CProviderClient m_services;
    struct SPendingCommand
    {
        services::SDispatchedCommand dispatched;
        bool cancelled{};
    };

    SPendingCommand m_pending_commands[256];
    std::uint32_t m_command_head{ 0u }, m_command_count{ 0u };
    const native::SWindowAdapter& m_adapter;
    platform::threading::SAwakeClock m_clock;
    void service_report_child() noexcept;
    void report_child_notice(const modules::SInvocation& invocation) noexcept;
    SReportWorkerConfig m_report_config;
    services::SClientToken m_report_child;
    std::uint64_t m_prepare_aggregate{}, m_prepare_token{};
    services::SClientToken m_prepare_report, m_report_member;
    bool m_work_closed{}, m_membership_settled{}, m_report_prepared{}, m_ordinary_stop{};
    bool m_started{}, m_report_requested{}, m_report_ready{}, m_report_stop_sent{}, m_report_retired{}, m_report_stop_result{};
    SWindowRecord m_window;
    TUnorderedCollection<SWindowUse> m_uses;
    windows::SWindowAvailabilitySnapshot m_availability;
    windows::CWindowAvailabilityPublication m_availability_publication;
    TInstance<SWindowAvailabilityUse> m_availability_uses[8];
    std::uint32_t m_availability_failure{};
    bool m_creator_ready{}, m_availability_terminal{};
    static constexpr std::uint32_t k_input_slots = 1u + input::k_controller_capacity;
    TInstance<CInputConnection> m_inputs[k_input_slots];
    CDesktopInput m_desktop;
    const native::SControllerAdapter& m_controller_adapter;
    native::SControllers m_controllers;
    struct SDevice
    {
        native::SControllerInfo info;
        std::uint64_t token{};
    };
    SDevice m_devices[input::k_device_capacity];
    input::SCatalogueSnapshot m_catalogue;
    input::CControllerPublication m_catalogue_publication;
    struct SCatalogueUse
    {
        explicit SCatalogueUse(const platform::threading::SAwakeClock clock) noexcept : budget{ clock } {}
        input::SControllerCatalogueV1 view;
        services::SDispatchedCommand acquisition;
        services::SServiceBorrow borrow;
        services::SNotificationRegistration registration;
        ::threading::SNotificationEndpoint notification;
        modules::CHostEligibleBudget budget;
        services::EServiceQuiescence quiescence{ services::EServiceQuiescence::none };
        std::int32_t completion{ -1 };
        bool ready{}, closing{}, retirement_started{};
    };
    TInstance<SCatalogueUse> m_catalogues[8];
    std::uint64_t m_next_device{ 1u };
    std::uint32_t m_controller_turn{};
    bool m_controllers_started{}, m_controller_eligible{ true };
    bool m_input_runnable{};
    bool m_native_capture{}, m_releasing_capture{}, m_desktop_eligible{ true };
    std::uint64_t m_capture_epoch{};
    services::ServiceBorrowControl m_early_desktop;
    input::SSetCapture m_capture_request;
    std::int32_t m_capture_completion{ -1 };
    services::EServiceStatus m_capture_status{ services::EServiceStatus::success };
    TUnorderedCollection<SInputInstallation> m_input_installations;
    struct SConfiguration
    {
        TInstance<CInputConfiguration> data;
        input::SInstallationToken token;
        std::int32_t retirement{ -1 };
        bool retiring{ false };
    };

    struct SPreparation
    {
        explicit SPreparation(const platform::threading::SAwakeClock clock = {}) noexcept : budget{ clock } {}
        modules::CHostEligibleBudget budget;
        SchemaPrepareRequest request;
        services::SDispatchedCommand command;
        CAssetAcquisitionId acquisition;
        input::SInstallationToken token;
        std::int32_t configuration{ -1 }, completion{ -1 }, correlation{ -1 };
        bool requested{ false }, waiting{ false }, building{ false }, release_waiting{ false }, cancelled{ false };
    };
    SConfiguration m_configurations[8];
    SPreparation m_preparation;
    std::uint64_t m_next_installation{ 1u };
    std::int32_t m_next_conditioning{ 1 };
    bool m_configuration_runnable{ false };
    SCompletion m_completions[96]{};
    std::uint32_t m_use_count{ 0u }, m_native_depth{ 0u }, m_callback_depth{ 0u };
    modules::SRestrictionScope m_modal[2][8]{};
    std::uint32_t m_modal_depth[2]{};
    std::uint64_t m_next_window{ 1u };
    std::uint64_t m_source_generation{};
    std::uint64_t m_next_input{ 1u };
    std::uint32_t m_mapper_turn{};
    bool m_input_focus{ true };
    bool m_cancel_native{ false };
    bool m_stopping{ false }, m_failed{ false }, m_maintaining{ false }, m_native_first{ false };
    bool m_host_stop{ false };
};

}   //  namespace platform::runtime
