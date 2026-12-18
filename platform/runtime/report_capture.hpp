
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    report_capture.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    18 Nov 26
//
//  Installation-scoped serviced report worker. Native resources and submitted assets
//  are retired on their own lifecycle boundaries.

#pragma once

#include "native/report.hpp"
#include "framework/platform/report_validation.hpp"
#include "framework/module/module_execution.hpp"
#include "framework/assets/schema_messages.hpp"
#include "framework/services/provider_messages.hpp"
#include "framework/threading/messages/message_helpers.hpp"

namespace platform::runtime
{

struct SReportWorkerConfig
{
    const native::SReportAdapter& adapter;
    platform::threading::SAwakeClock clock;
};

class CReportCapture
{
public:
    CReportCapture(const modules::SExecutionContext& context, const SReportWorkerConfig& config) noexcept;
    [[nodiscard]] static const modules::SExecutionV1& descriptor() noexcept;
    [[nodiscard]] modules::EExecutionStatus handle(const modules::SInvocation& invocation,
        modules::SExecutionProgress& progress) noexcept;
    [[nodiscard]] bool retired() const noexcept;

private:
    enum class EPhase
    {
        bootstrap, send_schema, await_schema, release_declaration_view, await_declaration_release,
        register_service, await_registration, idle, admission_status, await_admission, start_native, discover,
        compact, author, compose, validate, publish, await_publication, failure_status, await_failure,
        release_result, await_release, dispose_result, await_disposal, dispose_declaration, await_declaration_disposal
    };

    struct SCompletion
    {
        services::ServiceReply reply;
        bool sent{};
    };

    [[nodiscard]] bool receive(const ::threading::CErasedPodMsg& message) noexcept;
    [[nodiscard]] bool command(const services::ServiceCommand& command) noexcept;
    [[nodiscard]] bool complete(const services::ServiceRequest& command, const services::EServiceStatus status,
        const reports::EStatus result) noexcept;
    [[nodiscard]] bool accept_schema(const SchemaProcessResult& result) noexcept;
    [[nodiscard]] bool submit(const modules::ESubmission result) noexcept;
    template<typename T> bool post(const std::int32_t slot, const T& value) noexcept
    {
        return submit(m_communication.submit({}, ::threading::make_pod_message(slot, value)));
    }
    void service() noexcept;
    void advance() noexcept;
    void begin_capture() noexcept;
    [[nodiscard]] std::uint64_t diagnostic_time() const noexcept;
    [[nodiscard]] std::uint64_t reply_delay() noexcept;
    void native_step() noexcept;
    void prepare_schema(const bool declarations) noexcept;
    void set_status(const bool admission) noexcept;
    void publish() noexcept;
    void fail_capture(const reports::SFailure failure) noexcept;
    void settle_capture() noexcept;
    std::uint64_t m_preparation_token{};
    void stop() noexcept;
    [[nodiscard]] bool runnable() const noexcept;

    const modules::CCommunication m_communication;
    const modules::SModuleInstance m_instance;
    const SReportWorkerConfig m_config;
    CLiveDocument m_type_source; // CResolvedTypes borrows its query source.
    schema::CResolvedTypes m_types;
    CAssetId m_declaration;
    CAssetAcquisitionId m_declaration_view;
    SSchemaProcessSuccess m_result;
    schema::CBakedDataBlock m_block;
    reports::CReportValidation m_validation;
    ::threading::CErasedOwnerMsg m_envelope;
#if defined(MV_INPUT_ACCEPTANCE)
    ::threading::CErasedPodMsg m_delayed_publication;
    bool m_publication_delayed{};
#endif
#if MV_PLATFORM_LINUX
    TPodVector<char> m_retry_display;
#endif
    TInstance<native::SReportSession> m_session;
    TInstance<CReportAuthor> m_author;
    TPodVector<platform_report_v1::PlatformDisplayModeValue> m_values;
    std::size_t m_catalogue{};
    std::uint64_t m_request{}, m_revision{}, m_capture{}, m_begin{}, m_operation{};
    std::uint64_t m_native_end{}, m_schema_start{}, m_validation_start{}, m_longest_call{}, m_longest_turn{};
    std::uint32_t m_attempts{}, m_calls{}, m_raw_modes{};
    services::SFacilityRegistration m_registration;
    services::ServiceRequest m_command;
    reports::SProviderStatus m_status;
    SCompletion m_completions[256]{};
    std::uint32_t m_completion_count{};
    EPhase m_phase{ EPhase::bootstrap };
    bool m_work_closed{}, m_bootstrap{}, m_schema_accepted{}, m_cancel_sent{}, m_ready{}, m_active{}, m_admitted{},
        m_initial{}, m_withdrawing{}, m_withdrawn{}, m_host_stop{}, m_stopping{}, m_fatal{}, m_failure_reported{}, m_busy{};
};

}   //  namespace platform::runtime
