
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    report_validation.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    18 Nov 26
//
//  Validates the complete portable report against the independent version-1 contract.

#pragma once

#include "framework/platform/report_messages.hpp"
#include "schema/baked_data_block.hpp"
#include "schema/data_operation.hpp"
#include "schema/resolved_types.hpp"

namespace platform::reports
{

// The caller retains the exact block and its acquisition until clear(). Each
// successful advance completes a bounded traversal or one schema binding phase.
class CReportValidation final
{
public:
    CReportValidation() noexcept = default;
    ~CReportValidation() noexcept { clear(); }
    CReportValidation(const CReportValidation&) = delete;
    CReportValidation& operator=(const CReportValidation&) = delete;
    [[nodiscard]] SFailure begin(const schema::CBakedDataBlock& block, const SCaptureIdentity capture,
        const schema::SDataOperationLimits limits, const schema::CResolvedTypes& canonical) noexcept;
    [[nodiscard]] SFailure advance(bool& complete) noexcept;
    void clear() noexcept;

private:
    CByteBuffer m_storage;
};

[[nodiscard]] SFailure validate_report(const schema::CBakedDataBlock& block, const SCaptureIdentity capture,
    const schema::SDataOperationLimits limits) noexcept;

}   //  namespace platform::reports
