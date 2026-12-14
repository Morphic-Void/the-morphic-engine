
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    render_prep.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    05 Dec 26
//
//  RenderPrep services admitted resources and test conversations through closure.

#include "runtime/render_prep.hpp"
#include "runtime/texture/basis_codec.hpp"
#include "debug/macros.hpp"

namespace rendering
{

CRenderPrep::CRenderPrep(const modules::SExecutionContext& context) noexcept
    : m_communication{ *context.communication }, m_batch{ *context.batch },
      m_requests{ m_batch, { this, &post_asset } }, m_tests{ m_communication, module_ids::rendering, m_requests }
{
}

CRenderPrep::~CRenderPrep() noexcept
{
    if (m_codec) basis_codec::shutdown();
}

bool CRenderPrep::start() noexcept
{
    m_codec = basis_codec::initialise();
    if (!shader_compiler::initialise_compiler())
    {
        MV_LOG(info, "RenderPrep: DXC is unavailable; shader requests will retain failure reports");
    }
    return m_codec && m_requests.initialise();
}

modules::ESubmission CRenderPrep::post_asset(void* const context, const threading::CErasedPodMsg& message) noexcept
{
    return static_cast<CRenderPrep*>(context)->m_communication.submit({}, message);
}

bool CRenderPrep::pending() const noexcept
{
    return m_close_external.value || m_requests.pending() || m_requests.jobs_pending() || m_tests.pending();
}

bool CRenderPrep::service(bool& continuation) noexcept
{
    bool success = true;
    if (m_close_external.value)
    {
        modules::SExecutionIntent intent;
        intent.kind = modules::SExecutionIntent::EKind::close_connection;
        intent.connection = m_close_external;
        const modules::ESubmission result = m_communication.submit(intent);
        if (result != modules::ESubmission::busy)
        {
            m_close_external = {};
            success = (result == modules::ESubmission::accepted) || (result == modules::ESubmission::closed);
        }
    }
    threading::SBatchResponse response;
    unsigned batches = 0u;
    while ((batches < 32u) && m_batch.receive(response))
    {
        ++batches;
        if (!response.correlation)
        {
            if (!m_pipelines || !m_pipeline_complete || !m_pipeline_complete(*m_pipelines, response))
            {
                success = false;
            }
        }
        else if (!m_requests.complete(response)) success = false;
    }
    const bool output_continuation = m_requests.progress();
    continuation = (batches == 32u) || output_continuation;
    if (!m_tests.progress()) success = false;
    unsigned results = 0u;
    SResourceResult result;
    std::int32_t correlation = -1;
    while ((results < 32u) && m_requests.receive(result, correlation))
    {
        ++results;
        if (!m_tests.complete(std::move(result), correlation)) success = false;
        result = {};
    }
    continuation = continuation || (results == 32u);
    return success && !m_requests.failed();
}

bool CRenderPrep::host(const threading::CErasedPodMsg& message) noexcept
{
    if (message.is_payload_a<AssetAcquireResult>() || message.is_payload_a<AssetReleaseResult>())
    {
        return m_requests.complete(message);
    }
    return (message.is_payload_a<AssetResult>() || message.is_payload_a<AssetDisposeResult>()) && m_tests.complete(message);
}

bool CRenderPrep::external(const connections::SToken token, const threading::CErasedPodMsg& message) noexcept
{
    if (m_close_external.value)
    {
        return m_close_external.value == token.value;
    }
    if (m_tests.can_read())
    {
        return m_tests.start(token, message);
    }
    // A second reply is already retained. Cancel this external conversation
    // without pausing the sibling lane or overwriting either response.
    m_close_external = token;
    return true;
}

}   //  namespace rendering
