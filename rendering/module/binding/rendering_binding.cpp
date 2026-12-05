
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    rendering_binding.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    21 Sep 26
//
//  Rendering module identity, exported functions, and bootstrap entry point.

#include "framework/system/system_ids.hpp"
#include <cstdint>      //  std::uint32_t

#include "framework/module/module_binding.hpp"

#if defined(MV_RENDERING_WORKER_FIXTURE)
#include "tests/rendering_workers/local_type_ids.hpp"
#else
#include "module/types/local_type_ids.hpp"
#endif
#include "runtime/rendering_execution.hpp"
#include "framework/module/module_binding_context.hpp"

#if defined(MV_RENDERING_WORKER_FIXTURE)
namespace render_worker_tests { const modules::SExecutionV1& fixture_coordinator() noexcept; }
#endif

namespace rendering::module_binding
{

//  Module-local configuration.
static constexpr module_ids::id_type k_advertised_module_id{ module_ids::rendering };
#if defined(MV_RENDERING_WORKER_FIXTURE)
static constexpr char k_implementation_name[]{ "rendering.workers-fixture" };
#else
static constexpr char k_implementation_name[]{ "rendering.main" };
#endif
static_assert(modules::valid_implementation_name(k_implementation_name, sizeof(k_implementation_name) - 1u));
static constexpr std::uint32_t k_advertised_version_minor{ 0u };

static modules::EBindingResult MV_STD_ABI_CALL query_function(
    const system_type_id function_type,
    const std::uint32_t functional_major,
    modules::FModuleFunction* const function) noexcept
{
    (void)functional_major;

    if (function == nullptr)
    {
        return modules::EBindingResult::invalid_argument;
    }
    *function = nullptr;

    (void)function_type;
    return modules::EBindingResult::unsupported_function;
}

static constexpr modules::SModuleBindingConfig k_binding_config = MV_MODULE_BINDING_CONFIG();

static modules::CModuleBindingContext s_binding{ k_binding_config };

}   //  namespace rendering::module_binding

MV_MODULE_EXPORT modules::EBindingResult MV_STD_ABI_CALL morphic_module_identity_v1(
    const std::uint32_t version, const std::uint32_t capacity, modules::SImplementationIdentity* const output) noexcept
{
    using namespace rendering::module_binding;
    static constexpr modules::SImplementationIdentity identity =
        modules::implementation_identity(k_advertised_module_id, k_implementation_name);
    return modules::advertise_implementation(identity, version, capacity, output);
}

MV_MODULE_EXPORT modules::EBindingResult MV_STD_ABI_CALL morphic_module_bootstrap_v1(modules::SBootstrapFunctions* const functions) noexcept
{
    return rendering::module_binding::s_binding.bootstrap(functions);
}

MV_MODULE_EXPORT modules::EBindingResult MV_STD_ABI_CALL morphic_module_execution_v1(const std::uint32_t capacity, modules::SExecutionV1* const execution) noexcept
{
    if (!execution || (capacity != sizeof(*execution)))
    {
        return modules::EBindingResult::invalid_argument;
    }
#if defined(MV_RENDERING_WORKER_FIXTURE)
    *execution = render_worker_tests::fixture_coordinator();
#else
    *execution = rendering::rendering_coordinator();
#endif
    return modules::EBindingResult::success;
}
