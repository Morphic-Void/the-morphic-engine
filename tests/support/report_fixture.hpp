
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    report_fixture.hpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    02 Dec 26
//
//  Exercises the real authored document and generic schema composition with controlled native rows.

#pragma once

#include "platform/runtime/report_candidate.hpp"
#include "data_model/document_parser.hpp"

namespace tests
{

inline bool compose_report(const platform::runtime::SReportCandidate& candidate, CBakedDocumentBlock& encoded,
    const CByteConstView declaration = platform::reports::schema_source(),
    schema::SSchemaProcessingDiagnostic* const processing = nullptr) noexcept
{
    CLiveDocument source;
    schema::CResolvedTypes types;
    schema::SDiagnostic diagnostic;
    if (!document_parser::parse(declaration, source).accepted() || !types.resolve(source, diagnostic))
    {
        return false;
    }
    platform::runtime::CReportAuthor author;
    if (!author.begin(candidate, types)) return false;
    while (!author.finished())
    {
        if (!author.append_batch(candidate, types)) return false;
    }
    CLiveDocument payload = author.take();
    const schema::SSchemaAssemblyPlan plan{ schema::ESchemaAssembly::compose_roles, schema::ESchemaOutput::runtime_data_block,
        2u, { 0, 1, 1 } };
    const schema::SSchemaProcessSource inputs[3]{ { &source }, { &payload } };
    schema::SSchemaProcessingDiagnostic error;
    if (schema::process_schema(plan, inputs, {}, encoded, error)) return true;
    if (processing) *processing = error;
    MV_LOG(info, "Report fixture schema stage {} reason {} operation {} limit {} requested {} allowed {}",
        static_cast<unsigned>(error.stage), static_cast<unsigned>(error.reason), static_cast<unsigned>(error.operation.reason),
        static_cast<unsigned>(error.operation.limit), error.operation.requested, error.operation.allowed);
    return false;
}

}   //  namespace tests
