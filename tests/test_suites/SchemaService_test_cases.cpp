
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    SchemaService_test_cases.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    06 Nov 26
//
//  Schema processing preserves inputs and destination at the shared credit boundary.

#include "schema/schema.hpp"
#include "tests/support/document_helpers.hpp"
#include "tests/support/test_context.hpp"

namespace
{
using tests::TTestContext;
using Output = schema::ESchemaOutput;
using Assembly = schema::ESchemaAssembly;
using Limit = schema::EDataOperationLimit;

void process_shared_budget(TTestContext& ctx)
{
    schema::SSchemaAssemblyPlan plan{ Assembly::compose_roles, Output::runtime_data_block, 3u, { 0, 1, 2 } };
    CLiveDocument types, instances, data;
    TEST_EXPECT(ctx, tests::parse_document(R"({"types":{}})", types));
    TEST_EXPECT(ctx, tests::parse_document(R"({"instances":{"u32":{"x":{"declaration":1}}}})", instances));
    TEST_EXPECT(ctx, tests::parse_document(R"({"data":{"u32":{"x":{"data":[3,4]}}}})", data));
    CBakedDocumentBlock before;
    TEST_EXPECT(ctx, document_translation::bake(data, before));
    const schema::SSchemaProcessSource sources[3]{ { &types }, { &instances }, { &data } };
    schema::SSchemaProcessingDiagnostic diagnostic;
    schema::SDataOperationLimits limits;
    CBakedDocumentBlock full;
    TEST_EXPECT(ctx, schema::process_schema(plan, sources, limits, full, diagnostic));
    if (!full.is_ready()) return;
    // Find the exact shared credit boundary. Every failing probe must preserve
    // all sources and the empty destination, including late typed bake failures.
    std::uint64_t low{}, high = limits.work_credits;
    while ((low + 1u) < high)
    {
        const std::uint64_t trial = low + ((high - low) >> 1u);
        limits.work_credits = trial;
        CBakedDocumentBlock candidate;
        if (schema::process_schema(plan, sources, limits, candidate, diagnostic)) high = trial;
        else
        {
            TEST_EXPECT(ctx, (!candidate.buffer_capacity() && (diagnostic.operation.limit == Limit::work_credits)));
            low = trial;
        }
    }
    CBakedDocumentBlock candidate;
    limits.work_credits = low;
    TEST_EXPECT(ctx, !schema::process_schema(plan, sources, limits, candidate, diagnostic));
    TEST_EXPECT(ctx, ((diagnostic.encoding == Output::runtime_data_block) &&
        (diagnostic.operation.requested > diagnostic.operation.allowed) && !candidate.buffer_capacity()));
    limits.work_credits = high;
    TEST_EXPECT(ctx, schema::process_schema(plan, sources, limits, candidate, diagnostic));
    TEST_EXPECT(ctx, tests::same_baked_document(data, before));
}

}   //  namespace

int run_schema_process_focused()
{
    tests::TTestContext ctx;
    process_shared_budget(ctx);
    return ctx.report("SchemaProcess");
}

void run_schema_service_cases(tests::TTestContext& ctx)
{
    process_shared_budget(ctx);
}
