
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_pipeline_artifact.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    09 Dec 26
//
//  Fixed triangle physical checks and rejecting, metadata-only runtime derivation.

#pragma once

#include "runtime/shader/shader_conditioning.hpp"

namespace rendering::vulkan
{

inline constexpr std::size_t k_pipeline_artifact_bytes = std::size_t{ 1u } << 20u;
inline constexpr std::uint32_t k_pipeline_schema_visits = 65536u, k_pipeline_schema_depth = 32u;
enum class EPipelineArtifact : std::uint32_t
{
    success, invalid_report, physical_mismatch, malformed, unsupported, limit, allocation_failed, reflection_failed
};

struct SPipelineArtifactDiagnostic
{
    EPipelineArtifact outcome{ EPipelineArtifact::success };
    std::uint32_t stage{}, group{}, member{}, word{}, field{}, expected{}, actual{};
};

struct SPipelinePhysical
{
    std::uint32_t stage{}, inputs{}, outputs{}, vertex_signed{}, position_invariant{};
    std::uint32_t resources{}, set{}, binding{}, scalar_width{}, scalar_signed{}, offset{}, stride{};
    std::uint32_t local_x{}, local_y{}, local_z{};
    bool operator==(const SPipelinePhysical& other) const noexcept;
};

struct SPipelineDerivation
{
    std::uint64_t original_hash{}, runtime_hash{};
    std::uint32_t original_words{}, runtime_words{}, removed_annotations{}, removed_extensions{};
    bool matrix{};
};

// Inputs are successful engine-produced reports, retained by the caller through
// both checks. Neither function repairs arbitrary external SPIR-V.
[[nodiscard]] EPipelineArtifact check_pipeline_physical(const shader::CShaderCompileReport& compilation,
    const shader_reflection::CResult& reflection, SPipelinePhysical& physical,
    SPipelineArtifactDiagnostic& diagnostic) noexcept;
[[nodiscard]] EPipelineArtifact derive_pipeline_runtime(const shader::CShaderCompileReport& original,
    shader::CShaderCompileReport& runtime, SPipelineDerivation& derivation,
    SPipelineArtifactDiagnostic& diagnostic) noexcept;

}   // namespace rendering::vulkan
