
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_audit_capture.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    06 Dec 26
//
//  RenderPrep-local capture admission, immutable publication and settled Host ownership.

#pragma once

#include "runtime/vulkan/audit/vulkan_audit_report.hpp"
#include "runtime/vulkan/device/vulkan_device.hpp"
#include "runtime/platform_dependency.hpp"
#include "framework/assets/schema_messages.hpp"

namespace rendering::vulkan
{

class CPrepPeer;
class CBaseline;

//==============================================================================
//  Audit requests, failures and results
//==============================================================================

enum class EDisplayMode : std::uint8_t { none, current, refresh };

enum class EAuditOutcome : std::uint8_t { success, busy, cancelled, not_pending, failed, exhausted };

struct SAuditRequest { std::uint64_t correlation{}; SConfig config; EDisplayMode display{ EDisplayMode::current }; SAuditLimits limits; };

struct SAuditNativeFailure
{
    std::uint32_t subject{};
    EQueryKind kind{};
    EQueryStatus status{ EQueryStatus::not_requested };
    EAuditLimit limit{};
    bool has_result{};
    VkResult result{ VK_SUCCESS };
    std::uint64_t requested{}, allowed{};
    char diagnostic[256]{};
};

enum class EAuditStage : std::uint8_t
{
    none, platform, association, snapshot, rebind, author, submit, host_block, compose, admission, transfer, publication
};

struct SAuditFailure
{
    EAuditStage stage{};
    schema::SDataOperationDiagnostic diagnostic;
};

struct SAuditResult
{
    std::uint64_t correlation{}, generation{};
    EAuditOutcome outcome{ EAuditOutcome::failed };
    SAuditProvenance provenance;
    bool published{}, retained_current{}, cleanup_complete{};
    CBakedDocumentBlock report;
    EOutcome bootstrap_status{ EOutcome::cancelled };
    SAuditNativeFailure native_failure;
    ESchemaProcessStatus schema_status{ ESchemaProcessStatus::invalid_request };
    SSchemaProcessFailure schema_failure;
    // A recoverable Platform failure can precede a separate local or Host failure.
    SAuditFailure platform_failure, local_failure;
};

//==============================================================================
//  Live device references and capture progress
//==============================================================================

struct SLiveDeviceReference { std::uint64_t capture{}; std::uint32_t device{}; };

class CAuditCapture final
{
public:
    explicit CAuditCapture(const modules::SExecutionContext& context) noexcept
        : m_communication{ *context.communication }, m_owner{ context.instance.value } {}
    // Correlations strictly increase for this owner lifetime; completed IDs never
    // acquire authority over a later capture, even after its result is consumed.
    EAuditOutcome capture(const SAuditRequest& request) noexcept;
    EAuditOutcome cancel(const std::uint64_t correlation) noexcept;
    bool take_result(SAuditResult& result) noexcept;
    bool read_current(CBakedDocumentBlock& report, SAuditProvenance& provenance) const noexcept;
    bool inspect_current(CDocumentWriteResult& result) const noexcept;
    bool live(const SLiveDeviceReference reference) const noexcept;
    EDeviceOutcome pin_selection(const SWorkerLink& link, const std::uint64_t instance,
        const std::uint64_t owner, const std::uint64_t capture, const SSelectionView*& view) noexcept;
    bool return_selection(const SWorkerLink& link, const std::uint64_t capture, const std::uint64_t instance) noexcept;
    bool selection_pinned() const noexcept { return m_selection_pinned; }
    void close() noexcept;
    void invalidate() noexcept;
    bool pending() const noexcept;
    bool host(const threading::CErasedPodMsg& message) noexcept;
    bool progress(CPrepPeer& peer, CPlatformDependency* const dependency, bool& continuation) noexcept;
    static bool owns_slot(const std::int32_t slot) noexcept { return (slot >= k_first_slot) && (slot < k_last_slot); }

private:
    friend class CPrepQualification; // Existing explicit module-test fixture observes local pending stages.
    friend class CBaseline;
    friend class CDevicePrep;
    friend struct SBaselineTestAccess;
    EAuditOutcome begin(const SAuditRequest& request) noexcept;
    bool m_baseline_reserved{};
    static constexpr std::int32_t k_first_slot = 0x30000000, k_last_slot = 0x40000000;
    enum class EPhase { idle, ensure, ensuring, access, acquiring, query_begin, query, dependency, dependency_wait,
        open, opening, read, reading, validate_source, traverse_source, snapshot_source, release_source, releasing_source,
        close_route, closing_route, bind_snapshot, author, schema, schema_wait, bind_output, compose,
        release_output, releasing_output, dispose, disposing, admit_combined, finish, result };
    bool next_slot() noexcept;
    bool submit(const threading::CErasedPodMsg& message, const EPhase waiting, bool& continuation) noexcept;
    bool source_grant(const services::SFacilityGrant grant) noexcept;
    void clear_views() noexcept;
    void discard_inputs() noexcept;
    void platform_failed(const EAuditStage stage) noexcept;
    bool admit(const schema::CBakedDataBlock& block) noexcept;
    void finish() noexcept;
    bool publish() noexcept;
    static bool query_step(void* const self, const SAccess& access) noexcept;
    const modules::CCommunication m_communication;
    const std::uint64_t m_owner;
    EPhase m_phase{};
    SAuditRequest m_request;
    SAuditResult m_result;
    CAuditQuery m_query;
    std::uint64_t m_next_capture{}, m_instance{}, m_grant{}, m_current_instance{}, m_current_grant{};
    std::int32_t m_next_slot{ k_first_slot }, m_slot{ -1 };
    std::uint64_t m_request_id{};
    bool m_closed{}, m_cancelled{}, m_acknowledged{}, m_cancel_sent{}, m_query_ok{}, m_source_valid{}, m_output_valid{}, m_slot_reserved{};
    services::SServiceRoute m_route;
    modules::SModuleInstance m_provider;
    services::SFacilityGrant m_source;
    SSchemaProcessSuccess m_output;
    threading::CErasedOwnerMsg m_envelope;
    CBakedDocumentBlock m_snapshot;
    schema::CBakedDataBlock m_platform_block, m_combined;
    schema::CDataBlockView m_platform_view;
    schema::CBakedDataBlock m_block;
    schema::CDataBlockView m_view;
    platform::reports::CReportValidation m_validation;
    CLiveDocument m_platform_types_source;
    schema::CResolvedTypes m_platform_types;
    CBakedDocumentBlock m_current;
    SAuditProvenance m_current_provenance;
    TPodVector<VkPhysicalDevice> m_device_map;
    SAuditFacts m_current_facts;
    SSelectionView m_selection;
    bool m_selection_pinned{}, m_selection_invalidated{};
};

}   //  namespace rendering::vulkan
