
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    report_validation.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    18 Nov 26
//
//  Validates the complete portable report against the independent version-1 contract.

#pragma once

#include "framework/platform/report.hpp"
#include "framework/platform/report_messages.hpp"
#include "schema/baked_data_block.hpp"
#include "schema/data_block_view.hpp"
#include "schema/data_operation.hpp"
#include "schema/resolved_types.hpp"

namespace platform::reports
{

using CModeReader = schema::TDataRecordReader<decltype(collections::modes)::Record, collections::modes_type>;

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
    // Same standalone rules. Keep the checked binding and its acquisition
    // unchanged until clear(). The caller applied the limits at bind time.
    [[nodiscard]] SFailure begin(const schema::CDataBlockView& view, const SCaptureIdentity capture,
        const schema::CResolvedTypes& canonical) noexcept;
    // The checked view and its backing remain protected until clear(). Only the
    // canonical Platform declarations and their exact rooted entries are admitted
    // as Platform content; unrelated declarations are outside this section.
    [[nodiscard]] SFailure begin_section(const schema::CDataBlockView& view,
        const schema::CDataEntryHandle header, const SCaptureIdentity capture,
        const schema::CResolvedTypes& canonical) noexcept;
    [[nodiscard]] SFailure advance(bool& complete) noexcept;
    // Available after completion, valid only for the original binding.
    [[nodiscard]] CModeReader mode_reader() const noexcept;
    void clear() noexcept;

private:
    [[nodiscard]] SFailure begin_borrowed(const schema::CDataBlockView& view,
        const schema::CDataEntryHandle header, const SCaptureIdentity capture,
        const schema::CResolvedTypes& canonical, const bool section) noexcept;
    CByteBuffer m_storage;
};

[[nodiscard]] SFailure validate_report(const schema::CBakedDataBlock& block, const SCaptureIdentity capture,
    const schema::SDataOperationLimits limits) noexcept;

}   //  namespace platform::reports
