
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    render_prep.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    05 Dec 26
//
//  Resource, batch, codec and external test obligations owned by RenderPrep.

#pragma once

#include "runtime/texture/texture_flow_tests.hpp"

namespace rendering
{

namespace vulkan { class CPipelinePrep; }

class CRenderPrep final
{
public:
    static constexpr thread_ids::id_type k_thread = thread_ids::render_prep;
    explicit CRenderPrep(const modules::SExecutionContext& context) noexcept;
    void bind(vulkan::CPipelinePrep& pipelines) noexcept;
    bool start() noexcept;
    void close() noexcept { m_tests.stop(); }
    bool service(bool& continuation) noexcept;
    bool host(const threading::CErasedPodMsg& message) noexcept;
    bool external(const connections::SToken token, const threading::CErasedPodMsg& message) noexcept;
    bool pending() const noexcept;
    ~CRenderPrep() noexcept;
private:
    friend struct SRenderPrepTestAccess;
    static modules::ESubmission post_asset(void* const context, const threading::CErasedPodMsg& message) noexcept;
    const modules::CCommunication m_communication;
    threading::CBatchClient& m_batch;
    vulkan::CPipelinePrep* m_pipelines{};
    bool (*m_pipeline_complete)(vulkan::CPipelinePrep&, const threading::SBatchResponse) noexcept{};
    CResourceRequests m_requests;
    CTextureFlowTests m_tests;
    connections::SToken m_close_external;
    bool m_codec{};
};

}   //  namespace rendering
