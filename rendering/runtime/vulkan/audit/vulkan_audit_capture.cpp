
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_audit_capture.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    06 Dec 26
//
//  Capture-local state machine: admitted work drains through release and temporary disposal.

#include "framework/system/system_ids.hpp"
#include <local_type_ids.hpp>
#include "runtime/vulkan/audit/vulkan_audit_capture.hpp"
#include "runtime/vulkan/vulkan_peer.hpp"
#include "framework/platform/report.hpp"
#include "framework/services/service_borrow.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include "data_model/document_parser.hpp"
#include "schema/operations/data_operation_internal.hpp"
#include "schema/operations/operation_meter.hpp"
#include "runtime/vulkan/baseline/vulkan_baseline_report.hpp"

namespace rendering::vulkan
{

EAuditOutcome CAuditCapture::capture(const SAuditRequest& request) noexcept
{
    if (m_baseline_reserved) return EAuditOutcome::busy;
    return begin(request);
}

EAuditOutcome CAuditCapture::begin(const SAuditRequest& request) noexcept
{
    if (m_closed) return EAuditOutcome::cancelled;
    if ((m_phase != EPhase::idle) || m_selection_pinned)
    {
        return EAuditOutcome::busy;
    }
    if (!request.correlation || (request.correlation <= m_request.correlation) || !request.limits.valid() ||
        (request.display > EDisplayMode::refresh))
    {
        return EAuditOutcome::failed;
    }
    if ((m_next_capture == UINT64_MAX) || (m_next_slot >= (k_last_slot - 16)))
    {
        return EAuditOutcome::exhausted;
    }
    m_request = request;
    m_result = {};
    m_result.correlation = request.correlation;
    m_result.provenance.owner = m_owner;
    m_result.provenance.capture = ++m_next_capture;
    m_result.provenance.platform_status = (request.display == EDisplayMode::none) ? EQueryStatus::not_requested : EQueryStatus::unavailable;
    m_query = {};
    m_slot_reserved = false;
    m_cancelled = m_acknowledged = m_cancel_sent = m_query_ok = m_source_valid = m_output_valid = false;
    m_phase = EPhase::ensure;
    return EAuditOutcome::success;
}

EAuditOutcome CAuditCapture::cancel(const std::uint64_t correlation) noexcept
{
    if ((m_phase == EPhase::idle) || (m_phase == EPhase::result) || (correlation != m_request.correlation))
    {
        return EAuditOutcome::not_pending;
    }
    m_cancelled = true;
    return EAuditOutcome::success;
}

void CAuditCapture::close() noexcept
{
    m_closed = true;
    m_cancelled = true;
    invalidate();
}

void CAuditCapture::invalidate() noexcept
{
    if ((m_phase != EPhase::idle) && (m_phase != EPhase::result)) m_cancelled = true;
    m_instance = m_grant = 0u;
    m_selection_invalidated = m_selection_pinned;
    if (!m_selection_pinned)
    {
        m_device_map = {};
        m_current_facts = {};
    }
    m_current_instance = m_current_grant = 0u;
    m_query.invalidate();
}

bool CAuditCapture::pending() const noexcept { return m_phase != EPhase::idle; }

bool CAuditCapture::take_result(SAuditResult& result) noexcept
{
    if (m_phase != EPhase::result) return false;
    result = std::move(m_result);
    m_phase = EPhase::idle;
    return true;
}

bool CAuditCapture::read_current(CBakedDocumentBlock& report, SAuditProvenance& provenance) const noexcept
{
    if (!m_current.is_ready() || report.is_ready())
    {
        return false;
    }
    schema::SDataOperationDiagnostic diagnostic;
    if (!copy_audit_block(m_current.buffer_bytes(), report, diagnostic))
    {
        return false;
    }
    provenance = m_current_provenance;
    return true;
}

bool CAuditCapture::inspect_current(CDocumentWriteResult& result) const noexcept
{
    schema::CBakedDataBlock block;
    schema::CDataBlockView view;
    schema::SDataBlockDiagnostic storage;
    schema::SDataOperationDiagnostic diagnostic;
    if (!m_current.is_ready() || !block.attach_borrowed(m_current.buffer_bytes(), storage) || !view.bind(block, {}, diagnostic))
    {
        return false;
    }
    result = inspect_audit(view);
    return result.report.succeeded();
}

bool CAuditCapture::live(const SLiveDeviceReference reference) const noexcept
{
    return m_current_instance && m_current_grant && (reference.capture == m_current_provenance.capture) && reference.device &&
        (reference.device <= m_device_map.size());
}

EDeviceOutcome CAuditCapture::pin_selection(const SWorkerLink& link, const std::uint64_t instance,
    const std::uint64_t owner, const std::uint64_t capture, const SSelectionView*& view) noexcept
{
    view = nullptr;
    if (m_closed) return EDeviceOutcome::cancelled;
    if (m_selection_pinned || ((m_phase != EPhase::idle) && (m_phase != EPhase::result)))
    {
        return EDeviceOutcome::busy;
    }
    if (!link.token.value || !link.local.value || !link.remote.value || !instance ||
        (instance != m_current_instance) || !m_current_grant || !m_current_facts.complete ||
        (m_current_facts.devices.size() != m_device_map.size()) || (m_device_map.size() > 64u) ||
        (owner && (owner != m_owner)) || (capture && (capture != m_current_provenance.capture)))
    {
        return EDeviceOutcome::stale;
    }
    m_selection = {};
    m_selection.link = link;
    m_selection.owner = m_owner;
    m_selection.capture = m_current_provenance.capture;
    m_selection.instance = instance;
    m_selection.facts = &m_current_facts;
    m_selection.devices = m_device_map.data();
    m_selection.count = static_cast<std::uint32_t>(m_device_map.size());
    m_selection_pinned = true;
    m_selection_invalidated = false;
    view = &m_selection;
    return EDeviceOutcome::success;
}

bool CAuditCapture::return_selection(const SWorkerLink& link, const std::uint64_t capture, const std::uint64_t instance) noexcept
{
    if (!m_selection_pinned || !m_selection.link.matches(link) || (capture != m_selection.capture) || (instance != m_selection.instance))
    {
        return false;
    }
    m_selection_pinned = false;
    m_selection = {};
    if (m_selection_invalidated)
    {
        m_device_map = {};
        m_current_facts = {};
        m_selection_invalidated = false;
    }
    return true;
}

bool CAuditCapture::next_slot() noexcept
{
    if (m_slot_reserved) return true;
    if (m_next_slot == k_last_slot) return false;
    m_slot = m_next_slot++;
    m_request_id = static_cast<std::uint64_t>(m_slot);
    m_acknowledged = m_cancel_sent = false;
    m_slot_reserved = true;
    return true;
}

bool CAuditCapture::submit(const threading::CErasedPodMsg& message, const EPhase waiting, bool& continuation) noexcept
{
    const modules::ESubmission status = m_communication.submit({}, message);
    if (status == modules::ESubmission::busy) return true;
    if (modules::accepted(status))
    {
        m_phase = waiting;
        m_slot_reserved = false;
        return status == modules::ESubmission::accepted;
    }
    if (status == modules::ESubmission::closed)
    {
        const bool fresh = (waiting == EPhase::opening) || (waiting == EPhase::reading);
        close();
        continuation = true;
        return fresh;
    }
    return false;
}

void CAuditCapture::clear_views() noexcept
{
    m_validation.clear();
    m_view.clear();
    m_block.clear();
}

void CAuditCapture::discard_inputs() noexcept
{
    clear_views();
    m_platform_view.clear();
    m_platform_block.clear();
    m_snapshot = {};
}

void CAuditCapture::platform_failed(const EAuditStage stage) noexcept
{
    discard_inputs();
    m_source_valid = false;
    m_result.platform_failure.stage = stage;
    m_query.facts().associations = {};
    m_result.provenance.platform_status = EQueryStatus::failed;
    m_result.provenance.platform = {};
    m_result.provenance.revision = 0u;
}

// Container checks can allocate scratch before a view exists. Keep failures
// distinguishable from bad input and never retain a temporary node handle.
template<class TAttach>
static bool attach_block(const CByteConstView bytes, schema::SDataOperationDiagnostic& diagnostic,
    const TAttach& attach) noexcept
{
    schema::detail::CDataOperation operation{ {} };
    schema::detail::CDataOperationScope scope{ operation };
    operation.stage(schema::EDataOperationStage::binding);
    schema::SDataBlockDiagnostic storage;
    if (operation.output(bytes.size()) && operation.source(bytes.data(), bytes.size()) &&
        operation.bytes_work(bytes.size()) && attach(storage) && schema::detail::data_healthy())
    {
        return true;
    }
    (void)operation.fail(schema::EDataOperationReason::invalid_input);
    operation.block_diagnostic(storage);
    operation.diagnose(diagnostic);
    return false;
}

bool CAuditCapture::source_grant(const services::SFacilityGrant grant) noexcept
{
    // An acquisition is an obligation even when its descriptor subsequently fails validation.
    m_source = grant;
    platform::reports::SProviderStatus status;
    if (platform::reports::snapshot(grant, m_provider, status))
    {
        MV_LOG(info, "Vulkan audit Platform grant capture {} acquisition {} provider {} capture {} revision {}",
            m_result.provenance.capture, grant.acquisition.query_value(), m_provider.value,
            status.completed_capture, grant.descriptor->revision);
    }
    m_phase = grant.acquisition ? EPhase::validate_source : EPhase::close_route;
    return !grant.descriptor || grant.acquisition;
}

bool CAuditCapture::host(const threading::CErasedPodMsg& pod) noexcept
{
    if (pod.query_async_slot() != m_slot) return false;
    services::OpenServiceResult opened;
    services::FacilityReadResult read;
    services::ServiceReply reply;
    SchemaProcessAccepted accepted;
    SchemaProcessResult schema;
    AssetReleaseResult released;
    AssetDisposeResult disposed;
    if ((m_phase == EPhase::opening) && pod.copy_payload_to(opened))
    {
        if (opened.request.value != m_request_id)
        {
            return false;
        }
        m_result.provenance.platform_service_status = static_cast<unsigned>(opened.status);
        m_route = opened.route;
        if ((opened.status == services::EServiceStatus::success) && opened.route.value && (opened.provider.value == m_provider.value)) m_phase = EPhase::read;
        else m_phase = m_route.value ? EPhase::close_route : EPhase::author;
        return true;
    }
    if ((m_phase == EPhase::reading) && pod.copy_payload_to(read))
    {
        if ((m_request.display != EDisplayMode::current) || (read.request.value != m_request_id) ||
            !read.layout.matches<services::FacilityReadResult>() || (read.mode != services::EFacilityRead::current_data))
        {
            return false;
        }
        m_result.provenance.platform_service_status = static_cast<unsigned>(read.status);
        if ((read.status == services::EServiceStatus::success) && read.available)
        {
            return source_grant(read.grant);
        }
        m_phase = EPhase::close_route;
        return true;
    }
    if (((m_phase == EPhase::reading) || (m_phase == EPhase::closing_route)) && pod.copy_payload_to(reply))
    {
        if ((reply.request.value != m_request_id) || (reply.route.value != m_route.value))
        {
            return false;
        }
        if (m_phase == EPhase::closing_route)
        {
            if ((reply.notice != services::EServiceNotice::completed) || reply.opcode)
            {
                return false;
            }
            if (reply.status == services::EServiceStatus::busy)
            {
                // A cancelled consumer wait can finish before the provider's
                // admitted work. This close request has settled, but the route
                // remains owned until a later asynchronous close can settle it.
                MV_LOG(info, "Vulkan audit close capture {} route {} request {} status busy",
                    m_result.provenance.capture, m_route.value, m_request_id);
                m_phase = EPhase::close_route;
                return true;
            }
            if ((reply.status != services::EServiceStatus::success) && (reply.status != services::EServiceStatus::stale))
            {
                return false;
            }
            // Host can retire an idle route after provider loss while our
            // independent snapshot remains protected. Exact stale means this
            // previously owned route is already absent, not an outstanding use.
            MV_LOG(info, "Vulkan audit close capture {} route {} request {} status {}",
                m_result.provenance.capture, m_route.value, m_request_id, static_cast<unsigned>(reply.status));
            m_route = {};
            m_phase = m_source_valid ? EPhase::bind_snapshot : EPhase::author;
            return true;
        }
        if ((m_request.display != EDisplayMode::refresh) || (reply.opcode != platform::reports::k_refresh))
        {
            return false;
        }
        if (reply.notice == services::EServiceNotice::acknowledged)
        {
            if (m_acknowledged) return false;
            m_acknowledged = true;
            return true;
        }
        if (reply.notice != services::EServiceNotice::completed)
        {
            return false;
        }
        m_result.provenance.platform_service_status = static_cast<unsigned>(reply.status);
        MV_LOG(info, "Vulkan audit refresh terminal capture {} route {} request {} status {}",
            m_result.provenance.capture, m_route.value, m_request_id, static_cast<unsigned>(reply.status));
        services::SFacilityGrant grant;
        if (platform::reports::refresh_grant(reply, grant))
        {
            return source_grant(grant);
        }
        m_phase = EPhase::close_route;
        return true;
    }
    if ((m_phase == EPhase::schema_wait) && pod.copy_payload_to(accepted))
    {
        if ((accepted.request_id.value != m_request_id) || (accepted.contract_version != 1u) || m_acknowledged)
        {
            return false;
        }
        m_acknowledged = true;
        return true;
    }
    if ((m_phase == EPhase::schema_wait) && pod.copy_payload_to(schema))
    {
        if ((schema.request_id.value != m_request_id) || (schema.contract_version != 1u) || schema.reserved ||
            ((schema.status == ESchemaProcessStatus::success) &&
             (schema.output_kind != schema::ESchemaOutput::runtime_data_block)))
        {
            return false;
        }
        m_result.schema_status = schema.status;
        if (schema.status == ESchemaProcessStatus::success)
        {
            m_output = schema.success;
            MV_LOG(info, "Vulkan audit schema grant capture {} acquisition {} temporary {}", m_result.provenance.capture,
                m_output.acquisition.query_value(), m_output.asset.query_value());
            m_phase = EPhase::bind_output;
            return m_acknowledged && m_output.acquisition && m_output.asset;
        }
        m_result.schema_failure = schema.failure;
        MV_LOG(info, "Vulkan audit schema failure capture {} status {} stage {} reason {} limit {} requested {} allowed {}",
            m_result.provenance.capture, static_cast<unsigned>(schema.status), static_cast<unsigned>(schema.failure.stage),
            static_cast<unsigned>(schema.failure.reason), static_cast<unsigned>(schema.failure.limit), schema.failure.requested, schema.failure.allowed);
        m_phase = EPhase::finish;
        return true;
    }
    if (((m_phase == EPhase::releasing_source) || (m_phase == EPhase::releasing_output)) && pod.copy_payload_to(released))
    {
        const bool source = m_phase == EPhase::releasing_source;
        const CAssetAcquisitionId acquisition = source ? m_source.acquisition : m_output.acquisition;
        if (released.acquisition != acquisition)
        {
            return false;
        }
        if (released.status == EAssetStatus::busy)
        {
            m_phase = source ? EPhase::release_source : EPhase::release_output;
            return true;
        }
        if (released.status != EAssetStatus::success)
        {
            return false;
        }
        MV_LOG(info, "Vulkan audit released acquisition {} capture {} source {}", acquisition.query_value(), m_result.provenance.capture, static_cast<unsigned>(source));
        if (source) { m_source = {}; m_phase = EPhase::close_route; }
        else { m_output.acquisition = {}; m_output.descriptor = nullptr; m_phase = EPhase::dispose; }
        return true;
    }
    if ((m_phase == EPhase::disposing) && pod.copy_payload_to(disposed))
    {
        if (disposed.asset != m_output.asset) return false;
        if ((disposed.status == EAssetStatus::busy) || (disposed.status == EAssetStatus::allocation_failed))
        {
            // A terminal refusal created no Host disposal operation. Ownership
            // remains here through cancellation/preparation and a serviced retry.
            m_phase = EPhase::dispose;
            return true;
        }
        if (disposed.status != EAssetStatus::success)
        {
            return false;
        }
        MV_LOG(info, "Vulkan audit disposed temporary {} capture {}", m_output.asset.query_value(), m_result.provenance.capture);
        m_output = {};
        m_phase = m_combined.loaded_ready() ? EPhase::admit_combined : EPhase::finish;
        return true;
    }
    return false;
}

bool CAuditCapture::query_step(void* const self, const SAccess& access) noexcept
{
    auto& capture = *static_cast<CAuditCapture*>(self);
    return (capture.m_phase == EPhase::query_begin) ? capture.m_query.begin(access, capture.m_request.limits) : capture.m_query.advance(access);
}

bool CAuditCapture::admit(const schema::CBakedDataBlock& block) noexcept
{
    schema::SDataOperationDiagnostic& diagnostic = m_result.local_failure.diagnostic;
    SAuditReaders readers;
    if (!m_view.bind(block, {}, diagnostic) || !validate_audit(m_view, m_result.provenance, {}, diagnostic, readers))
    {
        m_result.local_failure.stage = EAuditStage::admission;
        return false;
    }
    return true;
}

bool CAuditCapture::publish() noexcept
{
    if (!m_output_valid || m_cancelled || !m_query.facts().complete)
    {
        return true;
    }
    CBakedDocumentBlock current;
    if (!copy_audit_block(m_result.report.buffer_bytes().const_view(), current, m_result.local_failure.diagnostic))
    {
        m_result.local_failure.stage = EAuditStage::publication;
        return false;
    }
    // One owner path installs report, generation and handle map together.
    m_current = std::move(current);
    m_current_provenance = m_result.provenance;
    m_device_map = m_query.take_devices();
    m_current_facts = std::move(m_query.facts());
    m_current_instance = m_instance;
    m_current_grant = m_grant;
    m_result.generation = m_current_provenance.capture;
    m_result.published = true;
    return true;
}

void CAuditCapture::finish() noexcept
{
    discard_inputs();
    if (m_output_valid && !m_cancelled && m_combined.loaded_ready() && !m_combined.release_local(m_result.report))
    {
        m_result.local_failure.stage = EAuditStage::transfer;
        m_output_valid = false;
    }
    m_combined.clear();
    // Reserved scalar diagnostics remain useful when no schema candidate can be
    // constructed. Copy engine-authored text into the owned terminal result.
    for (std::size_t i = 0u; i < m_query.facts().queries.size(); ++i)
    {
        const SAuditQuery& query = m_query.facts().queries[i];
        if ((query.status != EQueryStatus::failed) && (query.status != EQueryStatus::limited))
        {
            continue;
        }
        SAuditNativeFailure& failure = m_result.native_failure;
        failure.subject = query.subject;
        failure.kind = query.kind;
        failure.status = query.status;
        failure.limit = query.limit;
        failure.has_result = query.has_result;
        failure.result = query.result;
        failure.requested = query.requested;
        failure.allowed = query.allowed;
        if (query.diagnostic)
        {
            std::size_t length{};
            while (((length + 1u) < sizeof(failure.diagnostic)) && query.diagnostic[length]) ++length;
            std::memcpy(failure.diagnostic, query.diagnostic, length);
            failure.diagnostic[length] = '\0';
        }
        break;
    }
    m_result.cleanup_complete = !m_source.acquisition && !m_output.acquisition && !m_output.asset && !m_route.value;
    m_result.outcome = m_cancelled ? EAuditOutcome::cancelled :
        ((m_output_valid && m_query.facts().complete) ? EAuditOutcome::success : EAuditOutcome::failed);
    if (!publish()) m_result.outcome = EAuditOutcome::failed;
    m_result.retained_current = !m_result.published && m_current.is_ready();
    m_query.invalidate();
    m_envelope = {};
    m_phase = EPhase::result;
    MV_LOG(info, "Vulkan audit terminal capture {} outcome {} published {} cleanup {}", m_result.provenance.capture,
        static_cast<unsigned>(m_result.outcome), static_cast<unsigned>(m_result.published), static_cast<unsigned>(m_result.cleanup_complete));
}

bool CAuditCapture::progress(CPrepPeer& peer, CPlatformDependency* const dependency, bool& continuation) noexcept
{
    if ((m_phase == EPhase::idle) || (m_phase == EPhase::result))
    {
        return true;
    }
    if (dependency && dependency->closed()) close();
    // Accepted outer capture grants no authority to submit a later new operation.
    if (m_cancelled)
    {
        switch (m_phase)
        {
            case EPhase::ensure: case EPhase::access: case EPhase::query_begin: case EPhase::query:
            case EPhase::dependency: case EPhase::dependency_wait: case EPhase::open:
            case EPhase::bind_snapshot: case EPhase::author: case EPhase::schema: case EPhase::admit_combined:
            {
                m_envelope = {};
                m_phase = m_route.value ? EPhase::close_route : EPhase::finish;
                break;
            }
            case EPhase::read:
            {
                m_phase = EPhase::close_route;
                break;
            }
            case EPhase::bind_output: case EPhase::compose:
            {
                discard_inputs();
                m_phase = EPhase::release_output;
                break;
            }
            case EPhase::validate_source: case EPhase::traverse_source: case EPhase::snapshot_source:
            {
                clear_views();
                m_phase = EPhase::release_source;
                break;
            }
            default:
            {
                break;
            }
        }
    }
    switch (m_phase)
    {
        case EPhase::ensure:
        {
            const EOutcome status = peer.control(EControl::ensure, 0u, m_request.config);
            if (status != EOutcome::success) { m_phase = EPhase::finish; continuation = true; break; }
            m_phase = EPhase::ensuring;
            continuation = true;
            break;
        }
        case EPhase::ensuring:
        {
            if (m_cancelled) (void)peer.cancel_control();
            SMessage result;
            if (!peer.take_result(result)) break;
            m_result.bootstrap_status = result.outcome;
            m_instance = result.generation;
            m_phase = (result.outcome == EOutcome::success) ? EPhase::access : EPhase::finish;
            continuation = true;
            break;
        }
        case EPhase::access:
        {
            if (peer.m_view && (peer.m_generation == m_instance)) m_phase = EPhase::query_begin;
            else m_phase = (peer.request_access(m_instance) == EOutcome::success) ? EPhase::acquiring : EPhase::finish;
            continuation = true;
            break;
        }
        case EPhase::acquiring:
        {
            if (peer.m_view) m_phase = EPhase::query_begin;
            else if (peer.m_access_phase == CPrepPeer::EAccessPhase::idle) m_phase = EPhase::finish;
            else break;
            continuation = true;
            break;
        }
        case EPhase::query_begin: case EPhase::query:
        {
            m_grant = peer.m_grant;
            m_query_ok = peer.query(&query_step, this);
            m_phase = m_query_ok ? (m_query.finished() ? EPhase::dependency : EPhase::query) : EPhase::finish;
            continuation = true;
            break;
        }
        case EPhase::dependency:
        {
            if (m_request.display == EDisplayMode::none) m_phase = EPhase::author;
            else if (dependency) { dependency->request(); m_phase = EPhase::dependency_wait; }
            else break;
            continuation = true;
            break;
        }
        case EPhase::dependency_wait:
        {
            if (!dependency) return false;
            if (dependency->available()) { m_provider = dependency->provider(); m_phase = EPhase::open; }
            else if (dependency->state() == CPlatformDependency::EState::unavailable) m_phase = EPhase::author;
            else break;
            continuation = true;
            break;
        }
        case EPhase::open:
        {
            if (!dependency || !dependency->available()) { m_phase = EPhase::author; continuation = true; break; }
            if (!next_slot()) return false;
            return submit(threading::make_pod_message(m_slot, platform::reports::open({ m_request_id })), EPhase::opening, continuation);
        }
        case EPhase::read:
        {
            if (!dependency || !dependency->available()) { m_phase = EPhase::close_route; continuation = true; break; }
            if (!next_slot()) return false;
            const threading::CErasedPodMsg request = (m_request.display == EDisplayMode::refresh) ?
                threading::make_pod_message(m_slot, platform::reports::refresh(m_route, { m_request_id })) :
                threading::make_pod_message(m_slot, platform::reports::read(m_route, { m_request_id }, services::EFacilityRead::current_data));
            return submit(request, EPhase::reading, continuation);
        }
        case EPhase::reading:
        {
            if (m_cancelled && m_acknowledged && !m_cancel_sent && (m_request.display == EDisplayMode::refresh))
            {
                const modules::ESubmission status = m_communication.submit({}, threading::make_pod_message(m_slot,
                    services::CancelServiceRequest{ m_route, { m_request_id } }));
                m_cancel_sent = modules::accepted(status);
                return m_cancel_sent || (status == modules::ESubmission::busy);
            }
            break;
        }
        case EPhase::validate_source:
        {
            platform::reports::SProviderStatus status;
            schema::SDiagnostic diagnostic;
            schema::SDataOperationDiagnostic& binding = m_result.platform_failure.diagnostic;
            schema::CDataValueView row;
            CByteConstView bytes;
            platform_report_v1::PlatformReportHeader header{};
            const auto* const descriptor = m_source.descriptor;
            m_source_valid = platform::reports::snapshot(m_source, m_provider, status) && descriptor &&
                attach_block(descriptor->bytes, binding, [&](schema::SDataBlockDiagnostic& storage)
                {
                    return m_block.attach_borrowed(descriptor->bytes, storage);
                }) &&
                m_view.bind(m_block, {}, binding) &&
                m_view.value(m_view.find_instance(CStringView{ "PlatformReportHeader" }, CStringView{ "report" }), 0u, row) &&
                m_view.bytes(row, bytes) && (bytes.size() == sizeof(header));
            if (m_source_valid)
            {
                std::memcpy(&header, bytes.data(), sizeof(header));
                // Current retains its capture while provider status may describe a
                // later failed attempt. A refresh grant is the atomic publication
                // result and must identify that successful completed capture.
                const bool succeeded = status.last_update == platform::reports::ELastUpdate::succeeded;
                m_source_valid = header.capture_id && (header.platform_instance == m_provider.value) &&
                    (status.completed_capture >= header.capture_id) && (!succeeded || (status.completed_capture == header.capture_id)) &&
                    ((m_request.display != EDisplayMode::refresh) || (succeeded && !status.in_progress));
                m_result.provenance.platform = { m_provider, header.capture_id };
                m_result.provenance.provider_status = status;
                m_result.provenance.revision = descriptor->revision;
                if (m_source_valid && !m_platform_types.declaration_count())
                {
                    m_source_valid = document_parser::parse(platform::reports::schema_source(), m_platform_types_source).accepted() &&
                        m_platform_types.resolve(m_platform_types_source, diagnostic);
                }
                if (m_source_valid)
                {
                    m_source_valid = m_validation.begin(m_view, m_result.provenance.platform, m_platform_types).reason ==
                        platform::reports::EReason::none;
                }
            }
            MV_LOG(info, "Vulkan audit Platform source capture {} valid {} revision {}", m_result.provenance.capture,
                static_cast<unsigned>(m_source_valid), m_result.provenance.revision);
            if (!m_source_valid) platform_failed(EAuditStage::platform);
            m_phase = m_source_valid ? EPhase::traverse_source : EPhase::release_source;
            continuation = true;
            break;
        }
        case EPhase::traverse_source:
        {
            bool complete{};
            const platform::reports::SFailure failure = m_validation.advance(complete);
            if (failure.reason != platform::reports::EReason::none)
            {
                platform_failed(EAuditStage::platform);
                m_phase = EPhase::release_source;
            }
            else if (complete)
            {
                m_validation.clear();
                m_phase = EPhase::snapshot_source;
            }
            continuation = true;
            break;
        }
        case EPhase::snapshot_source:
        {
            if (!associate_platform(m_query.facts(), m_view, m_result.provenance))
            {
                platform_failed(EAuditStage::association);
            }
            else if (!copy_audit_block(m_view.file_bytes(), m_snapshot, m_result.platform_failure.diagnostic))
            {
                platform_failed(EAuditStage::snapshot);
            }
            else clear_views();
            m_phase = EPhase::release_source;
            continuation = true;
            break;
        }
        case EPhase::release_source:
        {
            m_source.descriptor = nullptr;
            if (!next_slot()) return false;
            return submit(threading::make_pod_message(m_slot, AssetReleaseRequest{ m_source.acquisition }), EPhase::releasing_source, continuation);
        }
        case EPhase::close_route:
        {
            if (!m_route.value)
            {
                m_phase = m_source_valid ? EPhase::bind_snapshot : EPhase::author;
                continuation = true;
                break;
            }
            if (!next_slot()) return false;
            return submit(threading::make_pod_message(m_slot, services::CloseServiceRequest{ m_route, { m_request_id } }), EPhase::closing_route, continuation);
        }
        case EPhase::bind_snapshot:
        {
            schema::SDataOperationDiagnostic& diagnostic = m_result.platform_failure.diagnostic;
            const bool attached = attach_block(m_snapshot.buffer_bytes().const_view(), diagnostic, [&](schema::SDataBlockDiagnostic& storage)
            {
                return m_platform_block.adopt_local(std::move(m_snapshot), storage);
            });
            if (!attached || !m_platform_view.bind(m_platform_block, {}, diagnostic))
            {
                platform_failed(EAuditStage::rebind);
            }
            else m_result.provenance.platform_status = EQueryStatus::success;
            m_phase = EPhase::author;
            continuation = true;
            break;
        }
        case EPhase::author:
        {
            if (!next_slot()) return false;
            m_envelope = threading::make_owner_message<SchemaProcessRequest>(m_slot);
            auto* const request = m_envelope.owner().payload<SchemaProcessRequest>();
            if (!request || !author_audit(m_query.facts(), m_result.provenance, request->inputs.slots[0].document))
            {
                m_result.local_failure.stage = EAuditStage::author;
                m_phase = EPhase::finish;
                continuation = true;
                break;
            }
            request->request_id = { m_request_id };
            request->output_kind = schema::ESchemaOutput::runtime_data_block;
            request->operation = schema::ESchemaAssembly::existing;
            request->input_count = 1u;
            request->inputs.slots[0].kind = ESchemaInput::owned_document;
            m_phase = EPhase::schema;
            continuation = true;
            break;
        }
        case EPhase::schema:
        {
            const modules::ESubmission status = m_communication.submit({}, std::move(m_envelope));
            if (status == modules::ESubmission::busy) break;
            if (!modules::accepted(status))
            {
                if (status == modules::ESubmission::closed) close();
                else m_result.local_failure.stage = EAuditStage::submit;
                m_phase = EPhase::finish;
                continuation = true;
                break;
            }
            m_phase = EPhase::schema_wait;
            m_slot_reserved = false;
            return status == modules::ESubmission::accepted;
        }
        case EPhase::schema_wait:
        {
            if (m_cancelled && m_acknowledged && !m_cancel_sent)
            {
                const modules::ESubmission status = m_communication.submit({}, threading::make_pod_message(m_slot, SchemaProcessCancel{ { m_request_id } }));
                m_cancel_sent = modules::accepted(status);
                return m_cancel_sent || (status == modules::ESubmission::busy);
            }
            break;
        }
        case EPhase::bind_output:
        {
            const auto* const descriptor = m_output.descriptor;
            schema::SDataOperationDiagnostic& diagnostic = m_result.local_failure.diagnostic;
            m_phase = EPhase::release_output;
            if (!descriptor || (descriptor->size != sizeof(*descriptor)) || (descriptor->version != 1u) ||
                (descriptor->kind != schema::ESchemaOutput::runtime_data_block) || descriptor->reserved)
            {
                diagnostic.reason = schema::EDataOperationReason::invalid_input;
                m_result.local_failure.stage = EAuditStage::host_block;
            }
            else if (!attach_block(descriptor->bytes, diagnostic, [&](schema::SDataBlockDiagnostic& storage)
            {
                return m_block.attach_asset(m_output.asset, descriptor->bytes, storage);
            }))
            {
                m_result.local_failure.stage = EAuditStage::host_block;
            }
            else if (m_source_valid)
            {
                // The private Vulkan contribution claims a Platform section it
                // does not yet contain. Only generic binding is valid here.
                if (m_view.bind(m_block, {}, diagnostic)) m_phase = EPhase::compose;
                else m_result.local_failure.stage = EAuditStage::host_block;
            }
            else if (admit(m_block))
            {
                m_output_valid = copy_audit_block(descriptor->bytes, m_result.report, diagnostic);
                if (!m_output_valid) m_result.local_failure.stage = EAuditStage::transfer;
            }
            if (m_phase == EPhase::release_output) discard_inputs();
            continuation = true;
            break;
        }
        case EPhase::compose:
        {
            const schema::CDataBlockView* const inputs[]{ &m_view, &m_platform_view };
            if (!schema::repack_data(inputs, 2u, {}, m_combined, m_result.local_failure.diagnostic))
            {
                m_result.local_failure.stage = EAuditStage::compose;
            }
            discard_inputs();
            m_phase = EPhase::release_output;
            continuation = true;
            break;
        }
        case EPhase::release_output:
        {
            m_output.descriptor = nullptr;
            if (!next_slot()) return false;
            return submit(threading::make_pod_message(m_slot, AssetReleaseRequest{ m_output.acquisition }), EPhase::releasing_output, continuation);
        }
        case EPhase::dispose:
        {
            if (!next_slot()) return false;
            return submit(threading::make_pod_message(m_slot, AssetDisposeRequest{ m_output.asset }), EPhase::disposing, continuation);
        }
        case EPhase::admit_combined:
        {
            // Both grants and the Host temporary have settled. Re-establish
            // every semantic invariant on the independent composition.
            m_output_valid = admit(m_combined);
            m_view.clear();
            m_phase = EPhase::finish;
            continuation = true;
            break;
        }
        case EPhase::finish:
        {
            finish();
            continuation = true;
            break;
        }
        default:
        {
            break;
        }
    }
    return true;
}

}   //  namespace rendering::vulkan
