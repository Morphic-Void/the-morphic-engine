
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_baseline.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    07 Dec 26
//
//  Explicit first-use load, comparison/adoption and exact-revision Host saving.

#include "framework/system/system_ids.hpp"
#include <local_type_ids.hpp>
#include "runtime/vulkan_baseline.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include "filesystem/logical_path.hpp"
#include "schema/blocks/data_block_format.hpp"
#include <cstring>

namespace rendering::vulkan
{

const char* CBaseline::path() const noexcept
{
    return m_configured ? m_path.cstring() : "state:/rendering_device_display_audit.bsd";
}

bool CBaseline::configure(const CStringView value) noexcept
{
    if (m_started || m_closed || !value.length())
    {
        return false;
    }
    std::size_t colon{};
    while ((colon < value.length()) && (value.cstring()[colon] != ':')) ++colon;
    if ((colon + 2u >= value.length()) || (value.cstring()[colon + 1u] != '/') ||
        !logical_path::valid_component(CStringView{ value.cstring(), colon }) ||
        logical_path::case_equal(CStringView{ value.cstring(), colon }, CStringView{ "native" }) ||
        !logical_path::valid_relative_file(CStringView{ value.cstring() + colon + 2u, value.length() - colon - 2u }))
    {
        return false;
    }
    CSimpleString copy;
    if (!copy.set(value.string(), value.length()))
    {
        return false;
    }
    m_path = std::move(copy);
    m_configured = true;
    return true;
}

EAuditOutcome CBaseline::admit(const std::uint64_t correlation) noexcept
{
    if (m_closed) return EAuditOutcome::cancelled;
    if (pending() || m_capture.pending() || m_capture.m_baseline_reserved)
    {
        return EAuditOutcome::busy;
    }
    if (!correlation || (correlation <= m_correlation))
    {
        return EAuditOutcome::failed;
    }
    if (m_next_slot >= (k_last_slot - 8))
    {
        return EAuditOutcome::exhausted;
    }
    m_capture.m_baseline_reserved = true;
    m_started = true;
    m_correlation = correlation;
    m_cancelled = m_retry = m_slot_reserved = false;
    m_result = {};
    m_result.correlation = correlation;
    m_result.load = m_load;
    m_result.load_status = m_last.load_status;
    m_result.file = m_last.file;
    m_result.validation = m_last.validation;
    m_phase = disk_known() ? EPhase::after_load : EPhase::load;
    return EAuditOutcome::success;
}

EAuditOutcome CBaseline::check(const SAuditRequest& request) noexcept
{
    if ((request.display == EDisplayMode::none) || (request.display > EDisplayMode::refresh) || !request.limits.valid())
    {
        return EAuditOutcome::failed;
    }
    const EAuditOutcome admitted = admit(request.correlation);
    if (admitted == EAuditOutcome::success) m_request = request;
    return admitted;
}

EAuditOutcome CBaseline::retry_save(const std::uint64_t correlation, const std::uint64_t revision) noexcept
{
    if (!revision || (revision != m_revision) || !m_usable)
    {
        return EAuditOutcome::failed;
    }
    const EAuditOutcome admitted = admit(correlation);
    if (admitted == EAuditOutcome::success)
    {
        m_retry = true;
        m_result.save = m_saved_equivalent ? EBaselineSave::saved_equivalent : EBaselineSave::unsaved;
    }
    return admitted;
}

EAuditOutcome CBaseline::cancel(const std::uint64_t correlation) noexcept
{
    if ((m_phase == EPhase::idle) || (m_phase == EPhase::result) || (correlation != m_correlation))
    {
        return EAuditOutcome::not_pending;
    }
    m_cancelled = true;
    return EAuditOutcome::success;
}

void CBaseline::close() noexcept
{
    m_closed = true;
    m_cancelled = true;
}

bool CBaseline::pending() const noexcept { return m_phase != EPhase::idle; }

const SBaselineComparison* CBaseline::pending_effect(std::uint64_t& correlation) const noexcept
{
    correlation = 0u;
    if (m_phase != EPhase::effects) return nullptr;
    correlation = m_correlation;
    return &m_result.comparison;
}

bool CBaseline::acknowledge_effect(const SBaselineEffectResult effect) noexcept
{
    if ((m_phase != EPhase::effects) || (effect.correlation != m_correlation) ||
        (effect.outcome == EBaselineEffect::pending) ||
        ((effect.outcome == EBaselineEffect::admission_closed) && !effect.epoch))
    {
        return false;
    }
    m_result.effect = effect;
    if (effect.outcome == EBaselineEffect::failed) m_result.outcome = EAuditOutcome::failed;
    m_phase = (!m_cancelled && (effect.outcome != EBaselineEffect::failed) && m_result.comparison.complete &&
        m_result.usability.usable) ? EPhase::adopt : EPhase::finish;
    return true;
}

bool CBaseline::disk_known() const noexcept
{
    return (m_load == EBaselineLoad::valid) || (m_load == EBaselineLoad::missing) || (m_load == EBaselineLoad::rejected);
}

SBaselineStatus CBaseline::status() const noexcept
{
    SBaselineStatus value = m_last;
    value.revision = m_revision;
    value.saved_revision = m_saved_revision;
    value.provenance = m_provenance;
    value.saved_provenance = m_saved_provenance;
    value.ready = m_adopted.is_ready();
    value.usable = m_usable;
    value.saved_equivalent = m_saved_equivalent;
    value.busy = pending();
    value.closed = m_closed;
    value.load = m_load;
    return value;
}

bool CBaseline::read(CBakedDocumentBlock& copy, SBaselineStatus& value) const noexcept
{
    value = status();
    if (!m_adopted.is_ready() || copy.is_ready())
    {
        return false;
    }
    schema::SDataOperationDiagnostic diagnostic;
    return copy_audit_block(m_adopted.buffer_bytes(), copy, diagnostic);
}

bool CBaseline::inspect(CDocumentWriteResult& result) const noexcept
{
    if (!m_adopted.is_ready()) return false;
    CBaselineReport checked;
    schema::SDataOperationDiagnostic diagnostic;
    if (checked.open(m_adopted.buffer_bytes(), diagnostic) != EBaselineValidation::valid)
    {
        return false;
    }
    result = inspect_audit(checked.view());
    return result.report.succeeded();
}

bool CBaseline::take_result(SBaselineResult& result) noexcept
{
    if (m_phase != EPhase::result) return false;
    result = std::move(m_result);
    m_phase = EPhase::idle;
    m_capture.m_baseline_reserved = false;
    return true;
}

bool CBaseline::next_slot() noexcept
{
    if (m_slot_reserved) return true;
    if (m_next_slot == k_last_slot) return false;
    m_slot = m_next_slot++;
    m_slot_reserved = true;
    return true;
}

bool CBaseline::prepare_load() noexcept
{
    if (m_envelope.has_message_type()) return true;
    if (!next_slot()) return false;
    m_envelope = threading::make_owner_message<AssetLoadRequest>(m_slot);
    AssetLoadRequest* const request = m_envelope.owner().payload<AssetLoadRequest>();
    if (!request || !request->file.set(path()))
    {
        return false;
    }
    request->format = EAssetFileFormat::raw;
    request->alignment = schema::detail::k_data_block_alignment;
    request->read_policy = EAssetReadPolicy::backing_file;
    request->maximum_input_bytes = schema::SDataOperationLimits{}.result_bytes;
    return true;
}

bool CBaseline::prepare_save() noexcept
{
    if (m_envelope.has_message_type()) return true;
    if (!next_slot()) return false;
    m_envelope = threading::make_owner_message<BakedAssetTransfer>(m_slot);
    BakedAssetTransfer* const request = m_envelope.owner().payload<BakedAssetTransfer>();
    if (!request || !request->storage.file.set(path()) ||
        !copy_audit_block(m_adopted.buffer_bytes().const_view(), request->storage.value, m_result.validation))
    {
        return false;
    }
    request->save = true;
    request->settings.format = EAssetFileFormat::baked;
    request->retention = EAssetRetention::discard;
    m_result.save_revision = m_revision;
    return true;
}

bool CBaseline::submit_owner(const EPhase waiting, bool& continuation) noexcept
{
    const modules::ESubmission sent = m_communication.submit({}, std::move(m_envelope));
    if (sent == modules::ESubmission::busy) return true;
    if (modules::accepted(sent))
    {
        m_phase = waiting;
        m_slot_reserved = false;
        if (waiting == EPhase::saving)
        {
            m_result.save_admitted = true;
            m_result.save = EBaselineSave::outcome_unknown;
        }
        MV_LOG(info, "Vulkan baseline admitted {} correlation {} slot {} revision {}", static_cast<unsigned>(waiting),
            m_correlation, m_slot, m_result.save_revision);
        return sent == modules::ESubmission::accepted;
    }
    m_envelope = {};
    if (sent == modules::ESubmission::closed) close();
    if (waiting == EPhase::loading)
    {
        m_load = m_result.load = EBaselineLoad::unresolved;
        m_phase = EPhase::after_load;
    }
    else
    {
        m_save_failed = true;
        m_result.save = m_cancelled ? EBaselineSave::cancelled : EBaselineSave::failed;
        m_phase = EPhase::finish;
    }
    continuation = true;
    return (sent == modules::ESubmission::closed) || (sent == modules::ESubmission::no_pipe);
}

bool CBaseline::dispose(const EPhase waiting) noexcept
{
    if (!next_slot()) return false;
    const modules::ESubmission sent = m_communication.submit({}, threading::make_pod_message(m_slot, AssetDisposeRequest{ m_asset }));
    if (sent == modules::ESubmission::busy) return true;
    if (!modules::accepted(sent)) return false;
    m_phase = waiting;
    m_slot_reserved = false;
    return sent == modules::ESubmission::accepted;
}

bool CBaseline::host(const threading::CErasedPodMsg& message) noexcept
{
    if (message.query_async_slot() != m_slot) return false;
    AssetResult asset;
    AssetDisposeResult disposed;
    if (((m_phase == EPhase::loading) || (m_phase == EPhase::saving)) && message.copy_payload_to(asset))
    {
        if (asset.status > EAssetStatus::limit_exceeded)
        {
            return false;
        }
        if ((asset.kind == EAssetKind::file_diagnostic) && !asset.is_valid_file_diagnostic())
        {
            return false;
        }
        m_asset = asset.asset;
        if (m_phase == EPhase::saving)
        {
            m_result.save_status = asset.status;
            const bool saved = asset.status == EAssetStatus::success;
            m_result.save = saved ? EBaselineSave::saved : EBaselineSave::failed;
            m_save_failed = !saved;
            if (saved)
            {
                // No later adoption is admitted while this exact save is pending.
                if (m_result.save_revision != m_revision)
                {
                    return false;
                }
                m_saved_revision = m_revision;
                m_saved_provenance = m_provenance;
                m_saved_equivalent = true;
                m_save_required = false;
                m_load = EBaselineLoad::valid;
                m_result.outcome = EAuditOutcome::success;
            }
            else m_result.outcome = EAuditOutcome::failed;
            m_phase = m_asset ? EPhase::dispose_save : EPhase::finish;
            return true;
        }
        m_result.load_status = asset.status;
        if (asset.kind == EAssetKind::file_diagnostic) m_result.file = asset.file_diagnostic();
        m_load = EBaselineLoad::unresolved;
        if (asset.status == EAssetStatus::success)
        {
            if (!m_asset || (asset.kind != EAssetKind::raw))
            {
                return false;
            }
            m_loaded_bytes = asset.byte_view();
            if (!m_loaded_bytes.data()) return false;
            m_phase = m_cancelled ? EPhase::dispose_load : EPhase::validate_load;
        }
        else
        {
            // Only authenticated detailed outcomes establish absent/empty/oversize.
            if (asset.is_valid_file_diagnostic())
            {
                if (asset.status == EAssetStatus::not_found) m_load = EBaselineLoad::missing;
                if (asset.status == EAssetStatus::empty_file) m_load = EBaselineLoad::rejected;
                if (asset.status == EAssetStatus::limit_exceeded) m_load = EBaselineLoad::too_large;
            }
            m_phase = m_asset ? EPhase::dispose_load : EPhase::after_load;
        }
        m_result.load = m_load;
        return true;
    }
    if (((m_phase == EPhase::disposing_load) || (m_phase == EPhase::disposing_save)) && message.copy_payload_to(disposed))
    {
        if (disposed.asset != m_asset) return false;
        const bool load = m_phase == EPhase::disposing_load;
        if ((disposed.status == EAssetStatus::busy) || (disposed.status == EAssetStatus::allocation_failed))
        {
            // Host admitted no disposal operation. Keep the asset and retry
            // through the ordinary serviced submission/cleanup path.
            m_phase = load ? EPhase::dispose_load : EPhase::dispose_save;
            return true;
        }
        if (disposed.status != EAssetStatus::success)
        {
            return false;
        }
        m_asset = {};
        m_phase = load ? EPhase::after_load : EPhase::finish;
        return true;
    }
    return false;
}

void CBaseline::finish() noexcept
{
    m_comparison.clear();
    m_previous.clear();
    m_candidate.clear();
    m_loaded.clear();
    m_loaded_bytes = {};
    m_envelope = {};
    m_result.cleanup_complete = !m_asset && !m_capture.pending() &&
        (m_result.effect.outcome != EBaselineEffect::pending) && (m_result.effect.outcome != EBaselineEffect::failed);
    if (m_cancelled) m_result.outcome = EAuditOutcome::cancelled;
    m_last.last_correlation = m_correlation;
    m_last.last_outcome = m_result.outcome;
    m_last.load_status = m_result.load_status;
    m_last.save_status = m_result.save_status;
    m_last.file = m_result.file;
    m_last.validation = m_result.validation;
    m_last.save = m_result.save;
    m_phase = EPhase::result;
    MV_LOG(info, "Vulkan baseline terminal correlation {} outcome {} changes {} unresolved {} adopted {} revision {} save {} cleanup {}",
        m_correlation, static_cast<unsigned>(m_result.outcome),
        m_result.comparison.has_changes, m_result.comparison.has_unresolved, m_result.adopted, m_revision,
        static_cast<unsigned>(m_result.save), m_result.cleanup_complete);
}

bool CBaseline::progress(bool& continuation) noexcept
{
    if ((m_phase == EPhase::idle) || (m_phase == EPhase::result))
    {
        return true;
    }
    if (m_cancelled)
    {
        switch (m_phase)
        {
            case EPhase::load: case EPhase::after_load: case EPhase::capture:
            case EPhase::validate_candidate: case EPhase::adopt: case EPhase::save:
            {
                if (!m_adopted.is_ready() && (m_load == EBaselineLoad::valid)) m_load = EBaselineLoad::unresolved;
                if (m_phase == EPhase::save) m_result.save = EBaselineSave::cancelled;
                m_phase = EPhase::finish;
                break;
            }
            case EPhase::compare:
            {
                m_comparison.cancel();
                break;
            }
            case EPhase::validate_load:
            {
                m_phase = EPhase::dispose_load;
                break;
            }
            case EPhase::capturing:
            {
                (void)m_capture.cancel(m_capture.m_request.correlation);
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
        case EPhase::load:
        {
            if (!prepare_load())
            {
                m_envelope = {};
                m_load = m_result.load = EBaselineLoad::unresolved;
                m_result.load_status = EAssetStatus::allocation_failed;
                m_phase = EPhase::after_load;
                break;
            }
            return submit_owner(EPhase::loading, continuation);
        }
        case EPhase::validate_load:
        {
            const EBaselineValidation valid = m_loaded.open(m_loaded_bytes, m_result.validation);
            m_load = (valid == EBaselineValidation::valid) ? EBaselineLoad::valid :
                ((valid == EBaselineValidation::rejected) ? EBaselineLoad::rejected : EBaselineLoad::unresolved);
            if (valid == EBaselineValidation::rejected)
            {
                constexpr std::size_t evidence_limit = 64u << 10u;
                const std::size_t retained = std::min(m_loaded_bytes.size(), evidence_limit);
                m_result.rejected_size = m_loaded_bytes.size();
                m_result.rejected_truncated = retained != m_loaded_bytes.size();
                if (retained && m_result.rejected.reallocate(retained, retained, 1u))
                {
                    std::memcpy(m_result.rejected.data(), m_loaded_bytes.data(), retained);
                }
                else if (retained)
                {
                    // Preserve evidence before permitting replacement.
                    m_load = EBaselineLoad::unresolved;
                    m_result.validation.reason = schema::EDataOperationReason::allocation_failed;
                }
            }
            m_result.load = m_load;
            m_phase = EPhase::dispose_load;
            break;
        }
        case EPhase::dispose_load:
        {
            m_loaded_bytes = {};
            return dispose(EPhase::disposing_load);
        }
        case EPhase::after_load:
        {
            if ((m_load == EBaselineLoad::valid) && m_loaded.provenance().owner)
            {
                m_saved_provenance = m_loaded.provenance();
                if (!m_adopted.is_ready())
                {
                    if (m_revision == UINT64_MAX)
                    {
                        m_result.outcome = EAuditOutcome::exhausted;
                        m_phase = EPhase::finish;
                        break;
                    }
                    m_usable = baseline_usability(m_loaded.view()).usable;
                    m_provenance = m_loaded.provenance();
                    if (!m_loaded.release(m_adopted))
                    {
                        return false;
                    }
                    m_saved_revision = ++m_revision;
                    m_saved_equivalent = true;
                }
                // A successful late retry establishes disk status, never rolls
                // an independently adopted CPU observation back to older bytes.
                m_loaded.clear();
            }
            m_phase = m_retry ? EPhase::save : EPhase::capture;
            break;
        }
        case EPhase::capture:
        {
            if (m_capture.m_request.correlation == UINT64_MAX)
            {
                m_result.outcome = EAuditOutcome::exhausted;
                m_phase = EPhase::finish;
                break;
            }
            SAuditRequest request = m_request;
            request.correlation = m_capture.m_request.correlation + 1u;
            const EAuditOutcome started = m_capture.begin(request);
            m_phase = (started == EAuditOutcome::success) ? EPhase::capturing : EPhase::finish;
            m_result.outcome = started;
            break;
        }
        case EPhase::capturing:
        {
            if (!m_capture.take_result(m_result.capture))
            {
                return true;
            }
            m_phase = m_result.capture.report.is_ready() ? EPhase::validate_candidate : EPhase::finish;
            m_result.outcome = m_result.capture.outcome;
            break;
        }
        case EPhase::validate_candidate:
        {
            if ((m_candidate.open(m_result.capture.report.buffer_bytes().const_view(), m_result.validation) != EBaselineValidation::valid) ||
                (m_adopted.is_ready() && (m_previous.open(m_adopted.buffer_bytes().const_view(), m_result.validation) != EBaselineValidation::valid)))
            {
                m_result.outcome = EAuditOutcome::failed;
                m_phase = EPhase::finish;
                break;
            }
            m_result.usability = baseline_usability(m_candidate.view());
            if (!m_comparison.begin((m_adopted.is_ready() ? &m_previous.view() : nullptr), m_candidate.view()))
            {
                (void)m_comparison.take_result(m_result.comparison);
                m_result.outcome = EAuditOutcome::failed;
                m_result.effect = { m_correlation, 0u, EBaselineEffect::pending };
                m_phase = EPhase::effects;
                break;
            }
            m_phase = EPhase::compare;
            break;
        }
        case EPhase::compare:
        {
            (void)m_comparison.advance();
            if (!m_comparison.take_result(m_result.comparison))
            {
                break;
            }
            m_result.effect = { m_correlation, 0u, EBaselineEffect::pending };
            m_phase = EPhase::effects;
            if (!m_result.comparison.complete) m_result.outcome = EAuditOutcome::failed;
            break;
        }
        case EPhase::adopt:
        {
            if (m_revision == UINT64_MAX)
            {
                m_result.outcome = EAuditOutcome::exhausted;
                m_phase = EPhase::finish;
                break;
            }
            const bool equivalent = m_adopted.is_ready() && m_saved_equivalent &&
                !m_result.comparison.has_changes && !m_result.comparison.has_unresolved;
            m_save_required |= !m_adopted.is_ready() || (m_load == EBaselineLoad::missing) ||
                (m_load == EBaselineLoad::rejected) || m_result.comparison.has_changes || m_save_failed;
            CBakedDocumentBlock adopted;
            const SAuditProvenance provenance = m_candidate.provenance();
            if (!m_candidate.release(adopted)) return false;
            m_adopted = std::move(adopted);
            m_provenance = provenance;
            m_result.adoption_revision = ++m_revision;
            m_result.adopted = m_usable = true;
            m_saved_equivalent = equivalent;
            m_result.save = equivalent ? EBaselineSave::saved_equivalent : EBaselineSave::unsaved;
            m_phase = m_save_required ? EPhase::save : EPhase::finish;
            break;
        }
        case EPhase::save:
        {
            if (m_saved_equivalent && !m_save_failed)
            {
                m_result.save = EBaselineSave::saved_equivalent;
                m_result.outcome = EAuditOutcome::success;
                m_phase = EPhase::finish;
                break;
            }
            if (!disk_known())
            {
                m_result.save = EBaselineSave::inhibited;
                m_phase = EPhase::finish;
                break;
            }
            if (!prepare_save())
            {
                m_envelope = {};
                m_result.save = EBaselineSave::failed;
                m_result.save_status = EAssetStatus::allocation_failed;
                m_result.outcome = EAuditOutcome::failed;
                m_save_failed = true;
                m_phase = EPhase::finish;
                break;
            }
            return submit_owner(EPhase::saving, continuation);
        }
        case EPhase::dispose_save:
        {
            return dispose(EPhase::disposing_save);
        }
        case EPhase::finish:
        {
            finish();
            break;
        }
        case EPhase::effects:
        {
            // CPrepPeer services exact resource closures before releasing this
            // borrowed comparison view. Cancellation does not bypass the wait.
            return true;
        }
        default:
        {
            return true;
        }
    }
    continuation = true;
    return true;
}

}   // namespace rendering::vulkan
