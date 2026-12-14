
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    module_messages.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    03 Nov 26
//
//  Module lifecycle messages.

#pragma once

#include "framework/system/system_ids.hpp"
#include "foundation/system/system_type_registration.hpp"
#include "framework/module/module_binding.hpp"
#include "foundation/containers/StringBuffers.hpp"
#include "foundation/system/erased_owner_registration.hpp"

namespace modules
{

//==============================================================================
//  Module lifecycle: owning client requests and correlated notifications
//==============================================================================

enum class EModuleAction : std::uint8_t { ensure = 0, unload, replace, acquire };

enum class EModuleNotice : std::uint8_t { acknowledged = 0, completed };

enum class EModuleStatus : std::uint8_t
{
    success = 0,
    invalid_request,
    busy,
    not_loaded,
    allocation_failed,
    binding_failed,
    installation_failed,
    function_unavailable,
    unload_failed,
    delivery_failed,
    stale,
    closing,
    dependency_busy,
    dependency_cycle,
    not_ready
};

struct EnsureModuleRequest { SModuleSelector selector; };

struct AcquireModuleDependencyRequest { SModuleSelector selector; };

struct UnloadModuleRequest { module_ids::id_type module{}; SModuleInstance expected; };

struct ReplaceModuleRequest { module_ids::id_type module{}; SModuleInstance expected; SModuleSelector selector; };

// Host-owned transition value after decoding. Never submitted as a transport payload.
struct SModuleTransition
{
    SModuleSelector selector;
    module_ids::id_type module{};
    SModuleInstance expected;
    EModuleAction action{ EModuleAction::ensure };
};

struct ModuleResult
{
    module_ids::id_type module{};
    SModuleInstance instance, previous;
    std::uint64_t dependency{};
    const SImplementationIdentity* identity{};
    EModuleAction action{};
    EModuleNotice notice{ EModuleNotice::completed };
    EModuleStatus status{ EModuleStatus::invalid_request };
    bool available{};
};

//==============================================================================
//  Module state queries and subscriptions
//==============================================================================

enum class EModulePhase : std::uint32_t
{
    absent, loading, activating, ready, preparing, stopping, retiring, unloading, retained_failure
};

struct SubscribeModuleState {};

struct ReadModuleState { std::uint64_t subscription{}, consumed_notice{}; };

struct UnsubscribeModuleState { std::uint64_t subscription{}; };

struct ModuleStateChanged { std::uint64_t subscription{}, revision{}; };

struct ModuleStateRow
{
    module_ids::id_type module{};
    SModuleInstance instance;
    std::uint64_t revision{};
    const SImplementationIdentity* identity{};
    EModulePhase phase{};
    EModuleStatus failure{};
};

struct ModuleStateResult
{
    std::uint64_t subscription{}, revision{};
    std::uint32_t rows{};
    EModuleStatus status{};
};

static_assert(sizeof(EnsureModuleRequest) == 144u);
static_assert(sizeof(AcquireModuleDependencyRequest) == 144u);
static_assert(sizeof(UnloadModuleRequest) == 16u);
static_assert(sizeof(ReplaceModuleRequest) == 160u);
static_assert(sizeof(ModuleResult) == ((sizeof(void*) == 8u) ? 48u : 40u));
static_assert(sizeof(ModuleStateRow) == 40u);
static_assert(sizeof(ModuleStateResult) == 24u);
static_assert(sizeof(ReadModuleState) == 16u);
static_assert(sizeof(ModuleStateChanged) == 16u);
static_assert(sizeof(UnsubscribeModuleState) == 8u);
static_assert(sizeof(SubscribeModuleState) == 1u);

}   //  namespace modules

MV_REGISTER_SYSTEM_TYPE(modules::EnsureModuleRequest, system_type_ids::ensure_module);
MV_REGISTER_SYSTEM_TYPE(modules::AcquireModuleDependencyRequest, system_type_ids::acquire_module);
MV_REGISTER_SYSTEM_TYPE(modules::UnloadModuleRequest, system_type_ids::unload_module);
MV_REGISTER_SYSTEM_TYPE(modules::ReplaceModuleRequest, system_type_ids::replace_module);
MV_REGISTER_SYSTEM_TYPE(modules::SubscribeModuleState, system_type_ids::subscribe_module_state);
MV_REGISTER_SYSTEM_TYPE(modules::ReadModuleState, system_type_ids::read_module_state);
MV_REGISTER_SYSTEM_TYPE(modules::UnsubscribeModuleState, system_type_ids::unsubscribe_module_state);
MV_REGISTER_SYSTEM_TYPE(modules::ModuleStateChanged, system_type_ids::module_state_changed);
MV_REGISTER_SYSTEM_TYPE(modules::ModuleStateRow, system_type_ids::module_state_row);
MV_REGISTER_SYSTEM_TYPE(modules::ModuleStateResult, system_type_ids::module_state_result);
MV_REGISTER_SYSTEM_TYPE(modules::ModuleResult, system_type_ids::module_result);

#define MV_ERASED_OWNER_PAYLOAD(type) MV_REGISTER_ERASED_OWNER_PAYLOAD(type);
#define MV_ERASED_OWNER_PAYLOAD_WITH_STORAGE(type, member) MV_REGISTER_ERASED_OWNER_PAYLOAD(type);
#include "framework/module/module_owner_payloads.def"
#undef MV_ERASED_OWNER_PAYLOAD_WITH_STORAGE
#undef MV_ERASED_OWNER_PAYLOAD
