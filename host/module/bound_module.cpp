
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    bound_module.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    10 Aug 26
//
//  Validated module binding and native module lifetime.

#include "host/module/bound_module.hpp"

#include "foundation/debug/macros.hpp"
#include "foundation/memory/memory_context.hpp"

namespace modules
{

CBoundModule::~CBoundModule() noexcept
{
    if (!m_release_failed && !unbind())
    {
        MV_CRITICAL_EVENT("CBoundModule retained a native module after safe unload failed");
    }
}

EBindingResult CBoundModule::populate_core_functions(const std::uint32_t functional_major, SCoreFunctions& functions) const noexcept
{
    functions = {};
    if (m_release_failed || (m_bootstrap.populate_core_functions == nullptr))
    {
        return EBindingResult::invalid_argument;
    }

    return m_bootstrap.populate_core_functions(functional_major, &functions);
}

template<typename T>
static T required_export(const platform::module::NativeHandle handle, const char* const name) noexcept
{
    platform::module::SNativeError error;
    const T function = platform::module::find_function<T>(handle, name, error);
    if (!function)
    {
        MV_LOG_RICH(info, "Required module export %s unavailable: native code %u %s", name, error.code, error.text);
    }
    return function;
}

bool CBoundModule::bind(
    const platform::path::NativePath& path,
    const module_ids::id_type expected_advertised_module_id,
    const SImplementationIdentity& expected,
    const SAdvertisedIdentity& peer_identity) noexcept
{
    if (is_bound() || m_release_failed ||
        !module_ids::ops::is_valid_id(expected_advertised_module_id) ||
        !is_valid_advertised_identity(peer_identity))
    {
        return false;
    }

    platform::module::SNativeError error;
    m_native_module = platform::module::load(path, error);
    if (!m_native_module)
    {
        MV_LOG_RICH(info, "Module native load failed: implementation %s, native code %u %s", expected.name, error.code, error.text);
        return false;
    }

    const FModuleIdentity query = required_export<FModuleIdentity>(m_native_module, k_implementation_symbol_name);
    SImplementationIdentity advertised{};
    advertised.size = advertised.version = 0u;
    if (!query || (query(1u, sizeof(advertised), &advertised) != EBindingResult::success) ||
        (advertised.size != sizeof(advertised)) || (advertised.version != 1u) ||
        !valid_inline_name(advertised.name, advertised.name_length) ||
        (advertised.role != module_ids::ops::get_mount_point_id(expected_advertised_module_id)) ||
        (advertised.role != expected.role) || (advertised.name_length != expected.name_length) ||
        std::memcmp(expected.name, advertised.name, sizeof(expected.name)))
    {
        MV_LOG_RICH(error, "Module descriptor rejected: expected %s role %llu, advertised %.*s role %llu, size %u version %u",
            expected.name, static_cast<unsigned long long>(expected.role.raw_value()), static_cast<int>(sizeof(advertised.name)),
            advertised.name, static_cast<unsigned long long>(advertised.role.raw_value()), advertised.size, advertised.version);
        return false;
    }

    const FBootstrap bootstrap = required_export<FBootstrap>(m_native_module, k_bootstrap_symbol_name);
    SBootstrapFunctions bootstrap_functions;
    if ((bootstrap == nullptr) ||
        (bootstrap(&bootstrap_functions) != EBindingResult::success) ||
        (bootstrap_functions.query_advertised_identity == nullptr) ||
        (bootstrap_functions.install_peer_identity == nullptr) ||
        (bootstrap_functions.populate_core_functions == nullptr))
    {
        return false;
    }

    SAdvertisedIdentity module_identity;
    if ((bootstrap_functions.query_advertised_identity(&module_identity) != EBindingResult::success) ||
        !is_valid_advertised_identity(module_identity) ||
        (module_identity.advertised_module_id != expected_advertised_module_id) ||
        !functional_ranges_overlap(peer_identity, module_identity) ||
        (bootstrap_functions.install_peer_identity(&peer_identity) != EBindingResult::success))
    {
        return false;
    }

    m_bootstrap = bootstrap_functions;
    m_negotiated_functional_major = highest_common_functional_major(peer_identity, module_identity);
    SCoreFunctions core_functions;
    if ((populate_core_functions(m_negotiated_functional_major, core_functions) != EBindingResult::success) ||
        !core_functions.is_complete())
    {
        return false;
    }

    m_core = core_functions;
    m_advertised_peer_identity = peer_identity;
    m_advertised_module_identity = module_identity;
    return true;
}

bool CBoundModule::install(
    const system_id_registry::SSystemRegistryView& system_registry,
    const module_ids::id_type ambient_module_id,
    memory::CMemoryContext* const module_memory_context,
    std::atomic<std::uint64_t>* const sequence_counter,
    debug_system::CDebugServiceState* const debug_service) noexcept
{
    if (!is_bound() || !m_core.is_complete() || m_installed || m_release_failed ||
        !module_ids::ops::is_valid_id(ambient_module_id) ||
        (module_memory_context == nullptr) ||
        (sequence_counter == nullptr) ||
        !module_memory_context->is_usable() ||
        !module_memory_context->belongs_to_module(ambient_module_id) ||
        !module_memory_context->is_attribution_empty() ||
        (m_core.install_system_registry_view(&system_registry) != EBindingResult::success) ||
        (m_core.install_ambient_module_id(ambient_module_id) != EBindingResult::success) ||
        (m_core.install_module_memory_context(module_memory_context) != EBindingResult::success))
    {
        return false;
    }

    m_module_memory_context = module_memory_context;
    if ((m_core.install_sequence_counter(sequence_counter) != EBindingResult::success) ||
        (m_core.install_debug_service(debug_service) != EBindingResult::success))
    {
        return false;
    }

    m_installed = true;
    return true;
}

bool CBoundModule::query_function(const system_type_id function_type, FModuleFunction& function) const noexcept
{
    function = nullptr;
    if (!m_installed)
    {
        return false;
    }

    const EBindingResult result = m_core.query_function(function_type, m_negotiated_functional_major, &function);
    return (result == EBindingResult::success) && (function != nullptr);
}

EBindingResult CBoundModule::query_execution(SExecutionV1& execution) const noexcept
{
    execution = {};
    if (!m_installed)
    {
        return EBindingResult::invalid_argument;
    }
    const FQueryExecution query = required_export<FQueryExecution>(m_native_module, k_execution_symbol_name);
    if (!query) return EBindingResult::unsupported_function;
    SExecutionV1 candidate;
    candidate.size = candidate.version = candidate.invocation_size = candidate.progress_size = candidate.intent_size = 0u;
    candidate.asset_message_contract = 0u;
    if ((query(sizeof(candidate), &candidate) != EBindingResult::success) || !candidate.is_valid())
    {
        return EBindingResult::invalid_argument;
    }
    execution = candidate;
    return EBindingResult::success;
}

bool CBoundModule::prepare_host_call(const thread_ids::id_type thread, void* const provisioning) noexcept
{
    return prepare_thread(thread, provisioning);
}

EBindingResult CBoundModule::query_service_provider(SServiceProviderV1& provider) const noexcept
{
    provider = {};
    if (!m_installed) return EBindingResult::invalid_argument;
    platform::module::SNativeError error;
    const FQueryServiceProvider query = platform::module::find_function<FQueryServiceProvider>(
        m_native_module, k_service_provider_symbol_name, error);
    if (query == nullptr) return EBindingResult::unsupported_function;
    SServiceProviderV1 candidate;
    const EBindingResult result = query(sizeof(candidate), &candidate);

    //  An existing export must supply a valid advertisement.
    if (result != EBindingResult::success) return EBindingResult::invalid_argument;
    if (!candidate.is_valid())
    {
        return EBindingResult::invalid_argument;
    }
    provider = candidate;
    return EBindingResult::success;
}

bool CBoundModule::prepare_thread(const thread_ids::id_type thread_id, void* const thread_resources) noexcept
{
    return m_installed &&
        (m_core.install_ambient_thread_id(thread_id) == EBindingResult::success) &&
        (m_core.install_thread_provisioning(thread_resources) == EBindingResult::success) &&
        (m_core.install_thread_memory_context(nullptr) == EBindingResult::success);
}

bool CBoundModule::prepare_batch_thread(const thread_ids::id_type thread_id, memory::CMemoryContext* const memory_context) noexcept
{
    return m_installed && (memory_context != nullptr) && memory_context->is_usable() &&
        memory_context->belongs_to_module(m_advertised_module_identity.advertised_module_id) &&
        (m_core.install_ambient_thread_id(thread_id) == EBindingResult::success) &&
        (m_core.install_thread_memory_context(memory_context) == EBindingResult::success);
}

bool CBoundModule::unbind() noexcept
{
    if (m_release_failed) return false;
    if ((m_module_memory_context != nullptr) && !m_module_memory_context->is_attribution_empty())
    {
        return false;
    }

    platform::module::SNativeError error;
    if (!platform::module::unload(m_native_module, error))
    {
        m_release_failed = true;
        m_installed = false;
        MV_LOG_RICH(error, "Module native unload failed: native code %u %s", error.code, error.text);
        return false;
    }

    m_installed = false;
    m_module_memory_context = nullptr;
    m_negotiated_functional_major = 0u;
    m_advertised_peer_identity = {};
    m_advertised_module_identity = {};
    m_core = {};
    m_bootstrap = {};
    return true;
}

void CBoundModule::retain_until_process_exit() noexcept
{
    m_native_module = nullptr;
    m_installed = false;
    m_module_memory_context = nullptr;
    m_core = {};
    m_bootstrap = {};
}

}   //  namespace modules
