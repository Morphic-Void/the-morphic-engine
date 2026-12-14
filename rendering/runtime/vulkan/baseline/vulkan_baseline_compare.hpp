
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_baseline_compare.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    07 Dec 26
//
//  Bounded audit-domain comparison and owned typed dependency-impact evidence.

#pragma once

#include "runtime/vulkan/baseline/vulkan_baseline_report.hpp"
#include "containers/TInstance.hpp"

namespace rendering::vulkan
{

//==============================================================================
//  Change classification and reported values
//==============================================================================

enum class EBaselineSubject : std::uint8_t
{
    report, device, adapter, source, display, path, catalogue, query, environment, attachment_format
};

enum class EBaselineChange : std::uint8_t { added, removed, modified, coverage, unresolved };

enum class EBaselineImpact : std::uint8_t
{
    informational, invalidate_prior_environment, surface_configuration, attachment_format, new_use_not_authorised
};

enum class EBaselineValue : std::uint8_t { unsigned_integer, signed_integer, floating, text, absent, unknown, structure, array };

struct SBaselineValue
{
    EBaselineValue kind{};
    std::uint32_t field{}, component{};
    std::uint64_t unsigned_value{};
    std::int64_t signed_value{};
    double floating_value{};
    std::uint32_t text_first{}, text_count{};
};

//==============================================================================
//  Differences, impact and comparison results
//==============================================================================

struct SBaselineDifference
{
    EBaselineSubject subject{};
    EBaselineChange change{};
    std::uint32_t previous{}, candidate{}, field{};
    std::uint32_t previous_first{}, previous_count{}, candidate_first{}, candidate_count{};
};

struct SBaselineImpact
{
    EBaselineSubject subject{};
    EBaselineImpact reason{};
    std::uint32_t previous{}, candidate{}, difference{};
};

struct SBaselineComparison
{
    bool complete{}, has_changes{}, has_unresolved{}, no_baseline{};
    bool invalidate_prior_environment{};
    // One interrupted append can still report the exact established impact
    // without allocating or pretending its value evidence was retained.
    bool has_unstored_impact{};
    SBaselineImpact unstored_impact;
    // This checkpoint has no resource registry or execution/rebuild operation.
    enum class ERebuild : std::uint8_t { not_applicable };
    ERebuild rebuild{ ERebuild::not_applicable };
    schema::SDataOperationDiagnostic diagnostic;
    std::uint64_t work_used{}, peak_storage{};
    TPodVector<SBaselineDifference> differences;
    TPodVector<SBaselineImpact> impacts;
    TPodVector<SBaselineValue> values;
    TPodVector<std::uint8_t> text;
};

const char* baseline_field_name(const std::uint32_t field) noexcept;
bool baseline_field_coverage(const schema::CResolvedTypes& types) noexcept;

struct SCompareState;

class CBaselineComparison final
{
public:
    CBaselineComparison() noexcept;
    ~CBaselineComparison() noexcept;
    CBaselineComparison(const CBaselineComparison&) = delete;
    CBaselineComparison& operator=(const CBaselineComparison&) = delete;
    // Checked sources remain owned and immutable until clear/take_result.
    bool begin(const CBaselineReport* const previous, const CBaselineReport& candidate,
        const schema::SDataOperationLimits limits = {}) noexcept;
    bool advance() noexcept;
    void cancel() noexcept;
    bool finished() const noexcept;
    bool take_result(SBaselineComparison& result) noexcept;
    void clear() noexcept;
private:
    // The state borrows the result until reset or destruction.
    SBaselineComparison m_result;
    TInstance<SCompareState> m_state;
};

}   // namespace rendering::vulkan
