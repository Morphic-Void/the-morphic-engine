
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_baseline.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    07 Dec 26
//
//  One RenderPrep baseline workflow, reserved terminal and fixed logical writer.

#pragma once

#include "runtime/vulkan_audit_capture.hpp"
#include "runtime/vulkan_baseline_compare.hpp"

namespace rendering::vulkan
{

enum class EBaselineLoad : std::uint8_t { not_attempted, valid, missing, rejected, too_large, unresolved };
enum class EBaselineSave : std::uint8_t { not_requested, saved, saved_equivalent, unsaved, inhibited, failed, cancelled, outcome_unknown };
enum class EBaselineEffect : std::uint8_t { not_needed, pending, admission_closed, failed };
struct SBaselineEffectResult
{
    std::uint64_t correlation{}, epoch{};
    EBaselineEffect outcome{};
};
struct SBaselineStatus
{
    std::uint64_t revision{}, saved_revision{}, last_correlation{};
    SAuditProvenance provenance, saved_provenance;
    EBaselineLoad load{};
    EBaselineSave save{};
    EAuditOutcome last_outcome{ EAuditOutcome::not_pending };
    EAssetStatus load_status{ EAssetStatus::invalid_request }, save_status{ EAssetStatus::invalid_request };
    AssetFileDiagnostic file;
    schema::SDataOperationDiagnostic validation;
    bool ready{}, usable{}, saved_equivalent{}, busy{}, closed{};
};
struct SBaselineResult
{
    std::uint64_t correlation{}, adoption_revision{}, save_revision{};
    EAuditOutcome outcome{ EAuditOutcome::failed };
    EBaselineLoad load{};
    EBaselineSave save{};
    EAssetStatus load_status{ EAssetStatus::invalid_request }, save_status{ EAssetStatus::invalid_request };
    AssetFileDiagnostic file;
    schema::SDataOperationDiagnostic validation;
    SAuditResult capture;
    SBaselineComparison comparison;
    SBaselineEffectResult effect;
    SBaselineUsability usability;
    CByteBuffer rejected;
    std::uint64_t rejected_size{};
    bool rejected_truncated{}, adopted{}, cleanup_complete{}, save_admitted{};
};

class CBaseline final
{
public:
    CBaseline(const modules::SExecutionContext& context, CAuditCapture& capture) noexcept
        : m_communication{ *context.communication }, m_capture{ capture } {}
    bool configure(const CStringView path) noexcept;
    EAuditOutcome check(const SAuditRequest& request) noexcept;
    EAuditOutcome retry_save(const std::uint64_t correlation, const std::uint64_t revision) noexcept;
    EAuditOutcome cancel(const std::uint64_t correlation) noexcept;
    bool take_result(SBaselineResult& result) noexcept;
    SBaselineStatus status() const noexcept;
    bool read(CBakedDocumentBlock& copy, SBaselineStatus& status) const noexcept;
    bool inspect(CDocumentWriteResult& result) const noexcept;
    void close() noexcept;
    bool pending() const noexcept;
    bool progress(bool& continuation) noexcept;
    bool host(const threading::CErasedPodMsg& message) noexcept;
    const SBaselineComparison* pending_effect(std::uint64_t& correlation) const noexcept;
    bool acknowledge_effect(const SBaselineEffectResult effect) noexcept;
    static bool owns_slot(const std::int32_t slot) noexcept { return (slot >= k_first_slot) && (slot < k_last_slot); }
private:
    friend class CPrepPeer; // Existing explicit module-test fixture observes admitted save settlement.
    friend struct SBaselineTestAccess; // Controlled boundary/counter observations; no runtime operation.
    static constexpr std::int32_t k_first_slot = 0x40000000, k_last_slot = 0x50000000;
    enum class EPhase : std::uint8_t
    {
        idle, load, loading, validate_load, dispose_load, disposing_load, after_load,
        capture, capturing, validate_candidate, compare, adopt, save, saving,
        dispose_save, disposing_save, finish, effects, result
    };
    EAuditOutcome admit(const std::uint64_t correlation) noexcept;
    bool next_slot() noexcept;
    bool prepare_load() noexcept;
    bool prepare_save() noexcept;
    bool submit_owner(const EPhase waiting, bool& continuation) noexcept;
    bool dispose(const EPhase waiting) noexcept;
    bool disk_known() const noexcept;
    void finish() noexcept;
    const char* path() const noexcept;
    const modules::CCommunication m_communication;
    CAuditCapture& m_capture;
    CSimpleString m_path;
    EPhase m_phase{};
    std::uint64_t m_correlation{}, m_revision{}, m_saved_revision{};
    std::int32_t m_next_slot{ k_first_slot }, m_slot{ -1 };
    bool m_configured{}, m_started{}, m_closed{}, m_cancelled{}, m_retry{}, m_saved_equivalent{}, m_save_failed{};
    bool m_slot_reserved{}, m_usable{}, m_save_required{};
    SAuditRequest m_request;
    SBaselineResult m_result;
    SBaselineStatus m_last;
    EBaselineLoad m_load{};
    CBakedDocumentBlock m_adopted;
    SAuditProvenance m_provenance, m_saved_provenance;
    CBaselineReport m_loaded, m_previous, m_candidate;
    CBaselineComparison m_comparison;
    threading::CErasedOwnerMsg m_envelope;
    CAssetId m_asset;
    CByteConstView m_loaded_bytes;
};

}   // namespace rendering::vulkan
