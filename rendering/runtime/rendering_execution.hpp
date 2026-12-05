
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    rendering_execution.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    05 Dec 26
//
//  Execution descriptors and immutable per-child creation configuration.

#pragma once

#include "framework/module/module_execution.hpp"

namespace rendering
{

struct SWorkerConfiguration
{
    modules::SModuleInstance instance;
    thread_ids::id_type thread{};
};

[[nodiscard]] const modules::SExecutionV1& rendering_coordinator() noexcept;
[[nodiscard]] const modules::SExecutionV1& render_prep_execution() noexcept;
[[nodiscard]] const modules::SExecutionV1& rendering_execution() noexcept;

}   //  namespace rendering
