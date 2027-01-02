
//  Copyright (c) 2027 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    ai_execution.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    02 Jan 27
//
//  Dedicated service descriptor for the standard AI module coordinator.

#pragma once

#include "framework/module/module_execution.hpp"

namespace ai
{

[[nodiscard]] modules::SExecutionV1 ai_execution() noexcept;

}   //  namespace ai
