
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    report_candidate.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    18 Nov 26
//
//  Private translated observations for one capture attempt. Range targets are assigned by schema baking.

#pragma once

#include "framework/platform/report.hpp"
#include "platform/threading/awake_clock.hpp"
#include "schema/schema.hpp"
#include "containers/StringBuffers.hpp"
#include "containers/TPodVector.hpp"


namespace platform::runtime
{

struct SReportCandidate
{
    //  MSVC x86 needs explicit alignment for stack candidates read as schema records.
    alignas(platform_report_v1::PlatformReportHeader) platform_report_v1::PlatformReportHeader header{};
    TPodVector<platform_report_v1::PlatformAdapter> adapters;
    TPodVector<platform_report_v1::PlatformDisplaySource> sources;
    TPodVector<platform_report_v1::PlatformDisplay> displays;
    TPodVector<platform_report_v1::PlatformDisplayPath> paths;
    TPodVector<platform_report_v1::PlatformModeCatalogue> catalogues;
    TPodVector<platform_report_v1::PlatformDisplayModeValue> modes;
    TPodVector<platform_report_v1::PlatformNativeIdentity> identities;
    TPodVector<platform_report_v1::PlatformByte> bytes;
    TPodVector<platform_report_v1::PlatformQueryResult> queries;
    TPodVector<platform_report_v1::PlatformLogicalMonitor> monitors;
    TPodVector<platform_report_v1::PlatformMonitorMember> members;
    TPodVector<platform_report_v1::PlatformModeReference> preferred;
    std::uint32_t compact_preferred{};
    CStableStrings text;

    // Native rows are still counted before any canonicalisation.
    [[nodiscard]] bool compact_list(const std::size_t catalogue,
        TPodVector<platform_report_v1::PlatformDisplayModeValue>& values) noexcept;
};

class CReportAuthor
{
public:
    [[nodiscard]] bool begin(const SReportCandidate& candidate, const schema::CResolvedTypes& types) noexcept;
    [[nodiscard]] bool append_batch(const SReportCandidate& candidate, const schema::CResolvedTypes& types) noexcept;
    [[nodiscard]] bool finished() const noexcept { return m_table == std::extent_v<decltype(reports::k_collections)>; }
    [[nodiscard]] CLiveDocument take() noexcept { return std::move(m_document); }

private:
    CLiveDocument m_document;
    CNodeKey m_data, m_array;
    std::size_t m_table{}, m_ordinal{};
};

}   //  namespace platform::runtime
