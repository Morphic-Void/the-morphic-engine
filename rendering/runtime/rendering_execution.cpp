
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    rendering_execution.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    05 Dec 26
//
//  Serviced worker descriptors for preparation and execution in the Rendering module.

#include "framework/system/system_ids.hpp"
#include "module/types/local_type_ids.hpp"
#include "runtime/render_worker.hpp"
#include "runtime/render_prep.hpp"
#include "runtime/vulkan/vulkan_peer.hpp"

namespace rendering
{

const modules::SExecutionV1& rendering_execution() noexcept
{
    return TRenderWorker<SRenderingWork, vulkan::COwnerPeer>::descriptor();
}

const modules::SExecutionV1& render_prep_execution() noexcept
{
    return TRenderWorker<CRenderPrep, vulkan::CPrepPeer>::descriptor();
}

}   //  namespace rendering
