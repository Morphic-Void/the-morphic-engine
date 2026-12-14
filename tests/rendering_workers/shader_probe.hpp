
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    shader_probe.hpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    05 Dec 26
//
//  Compile one fixture pixel shader on the real RenderPrep execution.

#pragma once

#include "assets/internal/bundle_builder_io.hpp"
#include "rendering/runtime/shader/shader_compiler.hpp"
#include "debug/macros.hpp"

#include <cstring>

namespace render_worker_tests
{

inline bool compile_pixel_shader() noexcept
{
    static constexpr char name[]{ "probe.hlsl" };
    static constexpr char source[]{ "float4 main():SV_Target { return float4(1,0,0,1); }" };
    CLiveDocument inventory;
    if (!inventory.initialise() || !inventory.set_root_type(ELiveValueType::object))
    {
        return false;
    }
    const CNodeKey entry = inventory.create_object(CStringView{ name });
    if (!inventory.append_child(inventory.root(), entry).succeeded())
    {
        return false;
    }
    const bundle::SBuildSource file{ entry, source };
    CBakedDocumentBlock block;
    bundle::CBundleView view;
    const bundle::detail::SBuildIo io{ nullptr,
        [](void*, const char* const contents, std::size_t& size) noexcept
        {
            size = std::strlen(contents);
            return true;
        },
        [](void*, const char* const contents, const CByteView& destination) noexcept
        {
            std::memcpy(destination.data(), contents, destination.size());
            return true;
        } };
    if (!bundle::detail::build(inventory, inventory.root(), { &file, 1u }, block, view, io).succeeded())
    {
        return false;
    }
    shader::CCompileRequest request;
    if (!request.entries.initialise(1u) || !request.entries[0].source_path.set(name) || !request.entries[0].entry_point.set("main"))
    {
        return false;
    }
    request.entries[0].stage = shader::EStage::pixel;
    shader::CShaderCompileReport report;
    rendering::shader_compiler::compile(request, 0u, view, {}, report);
    if (report.status != shader::EStatus::success)
    {
        return false;
    }
    MV_LOG(info, "RenderPrep fixture pixel shader compiled");
    return true;
}

}   //  namespace render_worker_tests
