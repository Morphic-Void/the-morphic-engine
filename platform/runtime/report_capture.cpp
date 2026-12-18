
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    report_capture.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    02 Dec 26
//
//  Services the installation's report facility from declaration bootstrap through retirement.

#include "runtime/report_capture.hpp"
#include "runtime/input_acceptance.hpp"
#include "framework/module/TExecutionInstance.hpp"
#include "framework/platform/report_validation.hpp"
#include "data_model/document_parser.hpp"

#include <algorithm>

namespace platform::runtime
{

using namespace reports;
using services::EServiceStatus;
using modules::EExecutionStatus;
using platform::threading::EWaitError;

enum EReportSlot : std::int32_t
{
    schema_slot, registration_slot, status_slot, publication_slot, withdrawal_slot,
    release_slot, disposal_slot, declaration_release_slot, declaration_disposal_slot, completion_base
};

static std::uint64_t elapsed(const std::uint64_t start, const std::uint64_t end) noexcept
{
    return (start && (end >= start)) ? (end - start) : 0u;
}

CReportCapture::CReportCapture(const modules::SExecutionContext& context, const SReportWorkerConfig& config) noexcept
    : m_communication{ *context.communication }, m_instance{ context.instance }, m_config{ config }
{
}

static EExecutionStatus MV_STD_ABI_CALL create_worker(const modules::SExecutionContext* const context,
    void** const handle) noexcept
{
    if (!context || !handle || (context->size != sizeof(*context)) || (context->version != 1u) ||
        !context->communication || !context->execution || !context->creation_context || !context->instance.value)
    {
        return EExecutionStatus::invalid_argument;
    }
    const auto& config = *static_cast<const SReportWorkerConfig*>(context->creation_context);
    *handle = modules::TExecutionInstance<CReportCapture>::create(*context, config);
    return *handle ? EExecutionStatus::success : EExecutionStatus::failed;
}

static EExecutionStatus MV_STD_ABI_CALL handle_worker(void* const handle, const modules::SInvocation* const invocation,
    modules::SExecutionProgress* const progress) noexcept
{
    if (!handle || !modules::valid_execution_call(invocation, progress))
    {
        return EExecutionStatus::invalid_argument;
    }
    return modules::TExecutionInstance<CReportCapture>::get(handle)->handle(*invocation, *progress);
}

static EExecutionStatus MV_STD_ABI_CALL destroy_worker(void* const handle) noexcept
{
    if (!handle || !modules::TExecutionInstance<CReportCapture>::get(handle)->retired())
    {
        return EExecutionStatus::failed;
    }
    modules::TExecutionInstance<CReportCapture>::destroy(handle);
    return EExecutionStatus::success;
}

const modules::SExecutionV1& CReportCapture::descriptor() noexcept
{
    static constexpr modules::SExecutionV1 execution{ sizeof(modules::SExecutionV1), 1u, 0u,
        &create_worker, &handle_worker, &destroy_worker };
    return execution;
}

bool CReportCapture::submit(const modules::ESubmission result) noexcept
{
    if (modules::accepted(result)) return true;
    if (result == modules::ESubmission::busy) m_busy = true;
    else m_fatal = true;
    return false;
}

bool CReportCapture::complete(const services::ServiceRequest& command, const EServiceStatus status,
    const EStatus result) noexcept
{
    for (SCompletion& slot : m_completions)
    {
        if (slot.reply.request.value) continue;
        slot.reply = { command.route, command.request, command.opcode, services::EServiceNotice::completed, status };
        slot.reply.payload_size = 1u;
        slot.reply.payload[0] = static_cast<std::uint8_t>(result);
        ++m_completion_count;
        return true;
    }
    return false;
}

bool CReportCapture::command(const services::ServiceCommand& dispatched) noexcept
{
    if (!dispatched.operation || !dispatched.descriptor)
    {
        return false;
    }
    const auto& descriptor = *dispatched.descriptor;
    const auto& request = descriptor.command;
    if ((descriptor.contract.number != k_report_contract.number) || (descriptor.contract.version != k_report_contract.version) ||
        (request.opcode != k_refresh) || (request.flags != services::k_snapshot_on_success) || request.payload_size)
    {
        return complete(request, EServiceStatus::invalid_request, EStatus::invalid_request);
    }
    if (m_stopping || !m_active)
    {
        return complete(request, EServiceStatus::closing, EStatus::unavailable);
    }
    if (m_operation || m_admitted || m_initial)
    {
        return complete(request, EServiceStatus::busy, EStatus::update_in_progress);
    }
    // Admission occurs only on a later serviced turn. A cancellation observed
    // before that point retires the waiter without starting discovery.
    m_operation = dispatched.operation;
    m_command = request;
    return true;
}

void CReportCapture::prepare_schema(const bool declarations) noexcept
{
    m_bootstrap = declarations;
    m_schema_accepted = m_cancel_sent = false;
    m_envelope = ::threading::make_owner_message<SchemaProcessRequest>(schema_slot);
    auto* const request = m_envelope.owner().payload<SchemaProcessRequest>();
    if (!request)
    {
        if (declarations) m_fatal = true;
        else fail_capture({ EStage::schema, EReason::allocation_failed });
        return;
    }
    request->request_id = { ++m_request };
    if (declarations)
    {
        auto& input = request->inputs.slots[0];
        input.kind = ESchemaInput::owned_document;
        schema::SDiagnostic diagnostic;
        if (!document_parser::parse(schema_source(), m_type_source).accepted() || !m_types.resolve(m_type_source, diagnostic) ||
            !m_types.prepare_output(input.document, diagnostic))
        {
            m_fatal = true;
            return;
        }
        request->input_count = 1u;
        request->operation = schema::ESchemaAssembly::existing;
        request->output_kind = schema::ESchemaOutput::schema_document;
    }
    else
    {
        request->operation = schema::ESchemaAssembly::compose_roles;
        request->output_kind = schema::ESchemaOutput::runtime_data_block;
        request->input_count = 2u;
        request->inputs.slots[0].kind = ESchemaInput::retained_document;
        request->inputs.slots[0].asset = m_declaration;
        request->inputs.slots[1].kind = ESchemaInput::owned_document;
        request->inputs.slots[1].document = m_author->take();
        m_schema_start = diagnostic_time();
        MV_LOG(info, "Platform report instance {} capture {} compact and author elapsed ns {}", m_instance.value, m_capture,
            elapsed(m_native_end, m_schema_start));
        request->types_source = 0;
        request->instances_source = request->data_source = 1;
        m_author.reset();
        m_session.reset();
    }
    m_phase = EPhase::send_schema;
}

bool CReportCapture::accept_schema(const SchemaProcessResult& result) noexcept
{
    if ((m_phase != EPhase::await_schema) || (result.contract_version != 1u) || (result.request_id.value != m_request))
    {
        return false;
    }
    if (result.status != ESchemaProcessStatus::success)
    {
        MV_LOG(info, "Platform report instance {} capture {} schema status {} stage {} reason {} location {} {}",
            m_instance.value, m_capture, static_cast<unsigned>(result.status), static_cast<unsigned>(result.failure.stage),
            static_cast<unsigned>(result.failure.reason), result.failure.first, result.failure.second);
        if (m_bootstrap)
        {
            // Host admission can close after the declaration was posted but
            // before it was accepted. The correlated rejection carries no grant.
            const bool closed = m_work_closed && !m_schema_accepted && (result.status == ESchemaProcessStatus::busy) &&
                (result.failure.stage == ESchemaProcessStage::admission);
            m_fatal |= !m_stopping && !closed;
            m_phase = EPhase::idle;
        }
        else
        {
            EReason reason = EReason::invalid_data;
            if (result.status == ESchemaProcessStatus::limit_exceeded) reason = EReason::limit_exceeded;
            if (result.status == ESchemaProcessStatus::allocation_failed) reason = EReason::allocation_failed;
            if (result.status == ESchemaProcessStatus::delivery_failed) reason = EReason::transport_failed;
            if (result.status == ESchemaProcessStatus::cancelled) reason = EReason::closing;
            fail_capture({ EStage::schema, reason });
        }
        return true;
    }
    m_result = result.success;
    const auto kind = m_bootstrap ? schema::ESchemaOutput::schema_document : schema::ESchemaOutput::runtime_data_block;
    const auto* const view = m_result.descriptor;
    if (!m_schema_accepted || !m_result.asset || !m_result.acquisition || !view || (result.output_kind != kind) ||
        (view->kind != kind) || (view->size != sizeof(*view)) || (view->version != 1u) || view->reserved ||
        !view->bytes.size() || !view->bytes.data())
    {
        if (m_bootstrap)
        {
            m_phase = EPhase::release_result;
            m_fatal = true;
        }
        else fail_capture({ EStage::validation, EReason::invalid_data });
        return true;
    }
    if (m_bootstrap)
    {
        m_declaration = m_result.asset;
        m_declaration_view = m_result.acquisition;
        m_result = {};
        m_phase = EPhase::release_declaration_view;
    }
    else
    {
        m_validation_start = diagnostic_time();
        MV_LOG(info, "Platform report instance {} capture {} schema round trip ns {}", m_instance.value, m_capture,
            elapsed(m_schema_start, m_validation_start));
        m_phase = m_stopping ? EPhase::release_result : EPhase::validate;
    }
    return true;
}

void CReportCapture::begin_capture() noexcept
{
    m_initial = false;
    m_admitted = true;
    if (!++m_capture) ++m_capture;
    m_begin = m_native_end = m_schema_start = m_validation_start = m_longest_call = m_longest_turn = 0u;
    m_calls = m_raw_modes = m_attempts = 0u;
    m_catalogue = 0u;
    m_status.in_progress = true;
    m_phase = EPhase::admission_status;
}

void CReportCapture::fail_capture(const SFailure failure) noexcept
{
    MV_LOG(info, "Platform report instance {} capture {} failed at stage {} reason {} native domain {} error {}",
        m_instance.value, m_capture, static_cast<unsigned>(failure.stage), static_cast<unsigned>(failure.reason),
        static_cast<unsigned>(failure.domain), failure.native_error);
    m_validation.clear();
    m_block.clear();
    m_envelope = {};
    m_author.reset();
    m_session.reset();
#if MV_PLATFORM_LINUX
    m_retry_display.deallocate();
#endif
    m_values.deallocate();
    m_status = { m_capture, failure, (failure.reason == EReason::closing) ? ELastUpdate::cancelled : ELastUpdate::failed, false };
    m_phase = m_stopping ? EPhase::release_result : EPhase::failure_status;
}

void CReportCapture::settle_capture() noexcept
{
    if (m_operation)
    {
        const bool closing = m_stopping || (m_status.last_update == ELastUpdate::cancelled);
        m_fatal |= !complete(m_command, closing ? EServiceStatus::cancelled : EServiceStatus::native_failure,
            closing ? EStatus::interrupted : EStatus::failed);
    }
    m_operation = 0u;
    m_command = {};
    m_admitted = false;
}

std::uint64_t CReportCapture::diagnostic_time() const noexcept
{
    std::uint64_t now{};
    return (m_config.clock.read(now).code == EWaitError::none) ? now : 0u;
}

// Serviced progress is replaced even by unrelated callbacks. Keep the original
// deadline until a service turn can poll again, including across completions.
std::uint64_t CReportCapture::reply_delay() noexcept
{
    if ((m_phase != EPhase::discover) || !m_session->reply_check_ns)
    {
        return UINT64_MAX;
    }
    std::uint64_t now{};
    if (m_config.clock.read(now).code != EWaitError::none)
    {
        fail_capture({ EStage::capture, EReason::clock_failed });
        return UINT64_MAX;
    }
    if (now < m_session->reply_check_ns)
    {
        return m_session->reply_check_ns - now;
    }
    return 0u;
}

void CReportCapture::native_step() noexcept
{
    using namespace platform_report_v1;
    auto& session = *m_session;
    session.reply_check_ns = 0u;
    const native::EReportStep step = m_config.adapter.step(session);
    m_longest_call = std::max(m_longest_call, session.maximum_call_ns);
    m_calls = session.native_calls;
    m_raw_modes = session.raw_modes;
    if (step == native::EReportStep::failed) fail_capture(session.failure);
    else if (step == native::EReportStep::topology_changed)
    {
#if MV_PLATFORM_LINUX
        m_retry_display = std::move(session.display);
#endif
        m_session.reset();
        if (m_attempts == k_native_limits.capture_attempts) fail_capture({ EStage::capture, EReason::retry_exhausted });
        else m_phase = EPhase::start_native;
    }
    else if (step == native::EReportStep::finished)
    {
        auto& header = session.candidate.header;
        header.kind = PlatformReportKind::platform_report;
        header.schema_version = k_report_version;
        header.clock = PlatformClock::system_awake_ns;
        header.visibility_scope = PlatformVisibilityScope::calling_session;
        header.platform_instance = m_instance.value;
        header.capture_id = m_capture;
        header.capture_begin_ns = m_begin;
        header.capture_attempts = m_attempts;
        header.native_calls = m_calls;
        m_native_end = header.capture_end_ns;
        MV_LOG(info, "Platform report instance {} capture {} native begin {} end {} calls {} attempts {} longest call ns {} raw modes {}",
            m_instance.value, m_capture, m_begin, header.capture_end_ns, m_calls, m_attempts, m_longest_call, m_raw_modes);
        m_phase = EPhase::compact;
    }
}

void CReportCapture::set_status(const bool admission) noexcept
{
    services::FacilityStatusRequest update;
    update.request = { m_request + 1u };
    update.registration = m_registration;
    update.expected_revision = m_revision;
    update.status = encode_status(m_status);
    if (post(status_slot, update))
    {
        ++m_request;
        m_phase = admission ? EPhase::await_admission : EPhase::await_failure;
    }
}

void CReportCapture::publish() noexcept
{
    if (!m_envelope.has_owner())
    {
        m_envelope = ::threading::make_owner_message<services::FacilityPublishRequest>(publication_slot);
        auto* const request = m_envelope.owner().payload<services::FacilityPublishRequest>();
        if (!request)
        {
            fail_capture({ EStage::publication, EReason::allocation_failed });
            return;
        }
        request->request = { ++m_request };
        request->registration = m_registration;
        request->expected_revision = m_revision;
        request->source = m_result.acquisition;
        request->operation = m_operation;
        request->status = encode_status({ m_capture, {}, ELastUpdate::succeeded, false });
    }
#if defined(MV_INPUT_ACCEPTANCE)
    if (m_operation && acceptance::report_withdrawal_case() && !m_withdrawing && !m_withdrawn)
    {
        services::FacilityWithdrawRequest withdrawal;
        withdrawal.request = { UINT64_MAX };
        withdrawal.registration = m_registration;
        if (!post(withdrawal_slot, withdrawal)) return;
        m_withdrawing = true;
        if (!acceptance::withdrawal_issued(m_communication))
        {
            m_fatal = true;
            return;
        }
    }
#endif
    if (submit(m_communication.submit({}, std::move(m_envelope))))
    {
        m_phase = EPhase::await_publication;
    }
}

void CReportCapture::advance() noexcept
{
    // The Host closes ordinary submissions before provider preparation. Accepted
    // work can still settle, including a publication tied to a refresh operation.
    if (m_work_closed && ((m_phase == EPhase::register_service) || (m_phase == EPhase::admission_status) ||
        (m_phase == EPhase::failure_status) || (m_phase == EPhase::send_schema) ||
        ((m_phase == EPhase::publish) && !m_operation)))
    {
        stop();
        return;
    }
    switch (m_phase)
    {
        case EPhase::bootstrap:
        {
            prepare_schema(true);
            break;
        }
        case EPhase::send_schema:
        {
            if (submit(m_communication.submit({}, std::move(m_envelope))))
            {
                m_phase = EPhase::await_schema;
            }
            break;
        }
        case EPhase::release_declaration_view:
        {
            if (post(declaration_release_slot, AssetReleaseRequest{ m_declaration_view }))
            {
                m_phase = EPhase::await_declaration_release;
            }
            break;
        }
        case EPhase::register_service:
        {
            services::FacilityRegisterRequest request;
            request.request = { m_request + 1u };
            request.contract = k_report_contract;
            request.status = encode_status(m_status);
            request.kind = schema::ESchemaOutput::runtime_data_block;
            if (post(registration_slot, request))
            {
                ++m_request;
                m_phase = EPhase::await_registration;
            }
            break;
        }
        case EPhase::idle:
        {
            if (!m_stopping && m_active && (m_initial || m_operation))
            {
                begin_capture();
            }
            else if (m_stopping && m_declaration) m_phase = EPhase::dispose_declaration;
            break;
        }
        case EPhase::admission_status:
        case EPhase::failure_status:
        {
            set_status(m_phase == EPhase::admission_status);
            break;
        }
        case EPhase::start_native:
        {
            if (!m_session.emplace())
            {
                fail_capture({ EStage::capture, EReason::allocation_failed });
                break;
            }
            if (!m_attempts && (m_config.clock.read(m_begin).code != EWaitError::none))
            {
                fail_capture({ EStage::capture, EReason::clock_failed });
                break;
            }
            ++m_attempts;
#if MV_PLATFORM_LINUX
            m_session->display = std::move(m_retry_display);
#endif
            m_session->clock = m_config.clock;
            m_session->native_calls = m_calls;
            m_session->raw_modes = m_raw_modes;
            m_session->candidate.header.capture_id = m_capture;
            m_session->candidate.header.platform_instance = m_instance.value;
            m_session->candidate.header.native_limits = k_native_limits;
            m_session->candidate.header.schema_limits = schema_limits({});
            m_phase = EPhase::discover;
            break;
        }
        case EPhase::discover:
        {
            native_step();
            break;
        }
        case EPhase::compact:
        {
            SReportCandidate& candidate = m_session->candidate;
            if (m_catalogue < candidate.catalogues.size())
            {
                if (!candidate.compact_list(m_catalogue, m_values))
                {
                    fail_capture({ EStage::authoring, EReason::allocation_failed });
                    break;
                }
                ++m_catalogue;
            }
            else
            {
                candidate.modes = std::move(m_values);
                if (!m_author.emplace() || !m_author->begin(candidate, m_types))
                {
                    fail_capture({ EStage::authoring, EReason::allocation_failed });
                    break;
                }
                m_phase = EPhase::author;
            }
            break;
        }
        case EPhase::author:
        {
            if (!m_author->append_batch(m_session->candidate, m_types))
            {
                fail_capture({ EStage::authoring, EReason::allocation_failed });
            }
            else if (m_author->finished()) m_phase = EPhase::compose;
            break;
        }
        case EPhase::compose:
        {
            prepare_schema(false);
            break;
        }
        case EPhase::validate:
        {
            SFailure failure;
            bool complete{};
            if (!m_block.loaded_ready())
            {
                schema::SDataBlockDiagnostic error;
                failure = m_block.attach_asset(m_result.asset, m_result.descriptor->bytes, error) ?
                    m_validation.begin(m_block, { m_instance, m_capture }, {}, m_types) : SFailure{ EStage::validation, EReason::invalid_data };
            }
            else failure = m_validation.advance(complete);
            if (failure.reason != EReason::none) fail_capture(failure);
            else if (complete)
            {
                m_validation.clear();
                m_block.clear();
                MV_LOG(info, "Platform report instance {} capture {} validation elapsed ns {}", m_instance.value, m_capture,
                    elapsed(m_validation_start, diagnostic_time()));
                m_phase = EPhase::publish;
            }
            break;
        }
        case EPhase::publish:
        {
            publish();
            break;
        }
        case EPhase::release_result:
        {
            if (m_admitted) settle_capture();
            if (!m_result.acquisition) m_phase = EPhase::dispose_result;
            else if (post(release_slot, AssetReleaseRequest{ m_result.acquisition }))
            {
                m_result.descriptor = nullptr;
                m_phase = EPhase::await_release;
            }
            break;
        }
        case EPhase::dispose_result:
        {
            if (!m_result.asset) m_phase = EPhase::idle;
            else if (post(disposal_slot, AssetDisposeRequest{ m_result.asset }))
            {
                m_phase = EPhase::await_disposal;
            }
            break;
        }
        case EPhase::dispose_declaration:
        {
            if (post(declaration_disposal_slot, AssetDisposeRequest{ m_declaration }))
            {
                m_phase = EPhase::await_declaration_disposal;
            }
            break;
        }
        default:
        {
            break;
        }
    }
}

bool CReportCapture::receive(const ::threading::CErasedPodMsg& msg) noexcept
{
    using namespace services;
    const std::int32_t slot = msg.query_async_slot();
    ServiceCommand dispatched;
    ServiceRequestCancelled cancelled;
    FacilityActivated activated;
    if (msg.copy_payload_to(dispatched))
    {
        return command(dispatched);
    }
    if (msg.copy_payload_to(cancelled))
    {
        if (m_operation && !m_admitted && (m_command.route.value == cancelled.route.value) &&
            (m_command.request.value == cancelled.request.value))
        {
            if (!complete(m_command, EServiceStatus::cancelled, EStatus::interrupted))
            {
                return false;
            }
            m_operation = 0u;
            m_command = {};
        }
        return true;
    }
    if (msg.copy_payload_to(activated))
    {
        if (!activated.layout.matches<FacilityActivated>() || !m_ready || m_active ||
            (activated.registration.value != m_registration.value))
        {
            return false;
        }
        m_active = !m_stopping;
        m_initial = m_active;
        return true;
    }
    if ((slot >= completion_base) && (slot < (completion_base + static_cast<std::int32_t>(std::extent_v<decltype(m_completions)>))))
    {
        ProviderOperationResult result;
        SCompletion& entry = m_completions[slot - completion_base];
        if (!entry.sent || !msg.copy_payload_to(result) || (result.status != EServiceStatus::success))
        {
            return false;
        }
        entry = {};
        --m_completion_count;
        return true;
    }
    switch (slot)
    {
        case schema_slot:
        {
            SchemaProcessAccepted accepted;
            if (msg.copy_payload_to(accepted))
            {
                if ((m_phase != EPhase::await_schema) || m_schema_accepted || (accepted.contract_version != 1u) ||
                    (accepted.request_id.value != m_request))
                {
                    return false;
                }
                m_schema_accepted = true;
#if defined(MV_INPUT_ACCEPTANCE)
                if (m_operation && acceptance::report_preparation_case())
                {
                    MV_LOG(info, "H2 capture {} instance {} schema accepted {} service request {} operation {}", m_capture,
                        m_instance.value, m_request, m_command.request.value, m_operation);
                    if (!acceptance::hold_admitted_schema())
                    {
                        return false;
                    }
                }
#endif
                return true;
            }
            SchemaProcessResult result;
            return msg.copy_payload_to(result) && accept_schema(result);
        }
        case registration_slot:
        {
            FacilityRegisterResult result;
            if ((m_phase != EPhase::await_registration) || !msg.copy_payload_to(result) ||
                !result.layout.matches<FacilityRegisterResult>() || (result.request.value != m_request))
            {
                return false;
            }
            m_phase = EPhase::idle;
            if ((result.status == EServiceStatus::closing) && !result.registration.value)
            {
                stop();
                return true;
            }
            if ((result.status != EServiceStatus::success) || !result.registration.value)
            {
                return m_stopping;
            }
            m_registration = result.registration;
            m_ready = !m_stopping;
            return true;
        }
        case status_slot:
        {
            FacilityStatusResult result;
            if (!msg.copy_payload_to(result) || !result.layout.matches<FacilityStatusResult>() ||
                (result.request.value != m_request) || (result.registration.value != m_registration.value) ||
                ((m_phase != EPhase::await_admission) && (m_phase != EPhase::await_failure)))
            {
                return false;
            }
            const bool admission = m_phase == EPhase::await_admission;
            if (m_stopping || (result.status == EServiceStatus::stale) || (result.status == EServiceStatus::closing) ||
                (result.status == EServiceStatus::unavailable))
            {
                stop();
                m_phase = EPhase::release_result;
                return true;
            }
            if (result.status == EServiceStatus::busy)
            {
                m_phase = admission ? EPhase::admission_status : EPhase::failure_status;
                return true;
            }
            if ((result.status != EServiceStatus::success) || (result.revision != m_revision))
            {
                return false;
            }
            if (!admission) settle_capture();
            m_phase = admission ? EPhase::start_native : EPhase::release_result;
            return true;
        }
        case publication_slot:
        {
            FacilityPublishResult result;
            if ((m_phase != EPhase::await_publication) || !msg.copy_payload_to(result) ||
                !result.layout.matches<FacilityPublishResult>() || (result.request.value != m_request) ||
                (result.registration.value != m_registration.value))
            {
                return false;
            }
#if defined(MV_INPUT_ACCEPTANCE)
            if (m_operation && acceptance::report_preparation_case())
            {
                const bool withdrew = acceptance::report_withdrawal_case();
                if (withdrew == (result.status == EServiceStatus::success))
                {
                    return false;
                }
                if (!withdrew && !m_withdrawn)
                {
                    FacilityWithdrawRequest withdrawal;
                    withdrawal.request = { UINT64_MAX };
                    withdrawal.registration = m_registration;
                    if (m_publication_delayed || !post(withdrawal_slot, withdrawal))
                    {
                        return false;
                    }
                    m_withdrawing = true;
                    m_publication_delayed = true;
                    m_delayed_publication = msg;
                    MV_LOG(info, "H2 delayed accepted publication {} before withdrawal {}", result.request.value, withdrawal.request.value);
                    return true;
                }
                MV_LOG(info, "H2 publication settled capture {} request {} revision {} withdrawal {}", m_capture, m_request, result.revision, withdrew);
                if (!acceptance::report_publication_result())
                {
                    return false;
                }
            }
#endif
            if (result.status == EServiceStatus::success)
            {
                if (!result.revision || (result.revision == m_revision) ||
                    (m_operation ? (result.completion == EFacilityCompletion::none) : (result.completion != EFacilityCompletion::none)))
                {
                    return false;
                }
                m_status = { m_capture, {}, ELastUpdate::succeeded, false };
                m_revision = result.revision;
                m_operation = 0u;
                m_command = {};
                m_admitted = false;
                m_phase = EPhase::release_result;
                MV_LOG(info, "Platform report instance {} capture {} published revision {} bytes {} consumer disposition {} longest worker turn ns {}",
                    m_instance.value, m_capture, m_revision, m_result.descriptor->bytes.size(), static_cast<unsigned>(result.completion), m_longest_turn);
            }
            else if ((result.status == EServiceStatus::busy) && !m_stopping) m_phase = EPhase::publish;
            else if (m_withdrawing || m_withdrawn)
            {
                fail_capture({ EStage::publication, EReason::closing });
                m_phase = EPhase::release_result;
            }
            else fail_capture({ EStage::publication, m_stopping ? EReason::closing : EReason::transport_failed });
            return true;
        }
        case withdrawal_slot:
        {
            FacilityWithdrawResult result;
            if (!m_withdrawing || !msg.copy_payload_to(result) || !result.layout.matches<FacilityWithdrawResult>() ||
                (result.registration.value != m_registration.value) || (result.request.value != UINT64_MAX) ||
                ((result.status != EServiceStatus::success) && (result.status != EServiceStatus::stale)))
            {
                return false;
            }
            m_withdrawing = false;
            // Other accepted mutations may still carry the old registration identity.
            m_withdrawn = true;
            MV_LOG(info, "Platform report withdrawal settled instance {} registration {}", m_instance.value, m_registration.value);
#if defined(MV_INPUT_ACCEPTANCE)
            if (m_publication_delayed)
            {
                m_publication_delayed = false;
                return receive(m_delayed_publication);
            }
#endif
            return true;
        }
        case release_slot:
        case declaration_release_slot:
        {
            AssetReleaseResult result;
            const bool declaration = slot == declaration_release_slot;
            auto& acquisition = declaration ? m_declaration_view : m_result.acquisition;
            if ((m_phase != (declaration ? EPhase::await_declaration_release : EPhase::await_release)) ||
                !msg.copy_payload_to(result) || (result.acquisition != acquisition) || (result.status != EAssetStatus::success))
            {
                return false;
            }
#if defined(MV_INPUT_ACCEPTANCE)
            if (acceptance::report_preparation_case())
            {
                MV_LOG(info, "H2 provider release instance {} capture {} grant {} declaration {}", m_instance.value, m_capture,
                    acquisition.query_value(), declaration);
            }
#endif
            acquisition = {};
            m_phase = declaration ? (m_stopping ? EPhase::idle : EPhase::register_service) : EPhase::dispose_result;
            return true;
        }
        case disposal_slot:
        case declaration_disposal_slot:
        {
            AssetDisposeResult result;
            const bool declaration = slot == declaration_disposal_slot;
            auto& asset = declaration ? m_declaration : m_result.asset;
            if ((m_phase != (declaration ? EPhase::await_declaration_disposal : EPhase::await_disposal)) ||
                !msg.copy_payload_to(result) || (result.asset != asset))
            {
                return false;
            }
            if (result.status == EAssetStatus::allocation_failed)
            {
                m_phase = declaration ? EPhase::dispose_declaration : EPhase::dispose_result;
                return true;
            }
            if (result.status != EAssetStatus::success)
            {
                return false;
            }
            MV_LOG(info, "Platform report disposal settled instance {} capture {} declaration {}", m_instance.value, m_capture, declaration);
            asset = {};
            m_phase = EPhase::idle;
            return true;
        }
        default:
        {
            return false;
        }
    }
}

void CReportCapture::stop() noexcept
{
    m_stopping = true;
    m_initial = false;
    m_envelope = {};
    switch (m_phase)
    {
        case EPhase::bootstrap:
        case EPhase::register_service:
        {
            m_phase = EPhase::idle;
            break;
        }
        case EPhase::send_schema:
        case EPhase::start_native:
        case EPhase::discover:
        case EPhase::compact:
        case EPhase::author:
        case EPhase::compose:
        case EPhase::validate:
        case EPhase::publish:
        case EPhase::admission_status:
        case EPhase::failure_status:
        {
            fail_capture({ EStage::lifecycle, EReason::closing });
            break;
        }
        default:
        {
            break;
        }
    }
    if (m_operation && !m_admitted) settle_capture();
}

bool CReportCapture::retired() const noexcept
{
    return m_stopping && (m_phase == EPhase::idle) && (!m_registration.value || m_withdrawn) &&
        !m_operation && !m_completion_count && !m_declaration && !m_declaration_view && !m_result.asset &&
        !m_result.acquisition && !m_envelope.has_owner() && !m_session && !m_author;
}

bool CReportCapture::runnable() const noexcept
{
    if (m_busy) return false;
    if (m_completion_count)
    {
        for (const SCompletion& completion : m_completions)
        {
            if (completion.reply.request.value && !completion.sent)
            {
                return true;
            }
        }
    }
    if (m_stopping && m_registration.value && !m_withdrawn && !m_withdrawing)
    {
        return true;
    }
    switch (m_phase)
    {
        case EPhase::idle:
        {
            return m_stopping ? static_cast<bool>(m_declaration) : (m_active && (m_initial || m_operation));
        }
        case EPhase::discover:
        {
            return !m_session->reply_check_ns;
        }
        case EPhase::await_schema:
        {
            return m_stopping && m_schema_accepted && !m_cancel_sent;
        }
        case EPhase::await_registration:
        case EPhase::await_admission:
        case EPhase::await_failure:
        case EPhase::await_publication:
        case EPhase::await_release:
        case EPhase::await_disposal:
        case EPhase::await_declaration_release:
        case EPhase::await_declaration_disposal:
        {
            return false;
        }
        default:
        {
            return true;
        }
    }
}

void CReportCapture::service() noexcept
{
    m_busy = false;
    if (m_stopping && m_registration.value && !m_withdrawn && !m_withdrawing)
    {
        // Independent correlation keeps outstanding publication/status results usable.
        services::FacilityWithdrawRequest request;
        request.request = { UINT64_MAX };
        request.registration = m_registration;
        m_withdrawing = post(withdrawal_slot, request);
        if (!m_withdrawing) return;
    }
    if (m_stopping && (m_phase == EPhase::await_schema) && m_schema_accepted && !m_cancel_sent)
    {
        m_cancel_sent = post(schema_slot, SchemaProcessCancel{ { m_request } });
        if (!m_cancel_sent) return;
    }
    // A stream of overlap completions must not starve a due reply.
    const std::uint64_t delay = reply_delay();
    if (!delay)
    {
        native_step();
        return;
    }
    if (m_completion_count)
    {
        for (std::size_t index = 0u; index < std::extent_v<decltype(m_completions)>; ++index)
        {
            SCompletion& entry = m_completions[index];
            if (!entry.reply.request.value || entry.sent)
            {
                continue;
            }
            entry.sent = post((completion_base + static_cast<std::int32_t>(index)), services::CompleteServiceRequest{ entry.reply });
            return;
        }
    }
    if (delay == UINT64_MAX) advance();
}

modules::EExecutionStatus CReportCapture::handle(const modules::SInvocation& invocation,
    modules::SExecutionProgress& progress) noexcept
{
    using modules::EExecutionEvent;
    if (invocation.event == EExecutionEvent::admission_closed)
    {
        m_work_closed = true;
    }
    else if (invocation.event == EExecutionEvent::prepare_shutdown)
    {
        m_preparation_token = invocation.notification.preparation;
#if defined(MV_INPUT_ACCEPTANCE)
        if (acceptance::report_preparation_case())
        {
            MV_LOG(info, "H2 provider preparation instance {} token {}", m_instance.value, m_preparation_token);
        }
#endif
        stop();
    }
    else if (invocation.event == EExecutionEvent::stop)
    {
#if defined(MV_INPUT_ACCEPTANCE)
        if (acceptance::report_preparation_case())
        {
            if (!retired() || m_publication_delayed)
            {
                return modules::EExecutionStatus::failed;
            }
            MV_LOG(info, "H2 provider stop with all obligations settled instance {}", m_instance.value);
        }
#endif
        m_host_stop = true;
        stop();
    }
    else if (invocation.event == EExecutionEvent::message)
    {
        if (!invocation.source.is_host() || !invocation.message || !receive(*invocation.message)) m_fatal = true;
    }
    else if ((invocation.event == EExecutionEvent::start) || (invocation.event == EExecutionEvent::service_async))
    {
        const std::uint64_t start = m_admitted ? diagnostic_time() : 0u;
        service();
        if (start) m_longest_turn = std::max(m_longest_turn, elapsed(start, diagnostic_time()));
    }
    if (m_fatal && !m_stopping) stop();
    progress = {};
    progress.ready = m_ready && !m_stopping;
    progress.next_wake_ns = reply_delay();
    progress.work_pending = !progress.next_wake_ns || runnable();
    progress.work_complete = m_host_stop && retired();
    if (m_preparation_token)
    {
        progress.preparation = m_preparation_token;
        progress.disposition = retired() ? modules::EPreparationDisposition::complete : modules::EPreparationDisposition::pending;
    }
    if (m_fatal && !m_failure_reported && retired())
    {
        m_failure_reported = true;
        return modules::EExecutionStatus::failed;
    }
    return modules::EExecutionStatus::success;
}

}   //  namespace platform::runtime
