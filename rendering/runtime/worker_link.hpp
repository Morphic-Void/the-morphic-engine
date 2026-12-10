
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    worker_link.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    06 Dec 26
//
//  Exact sibling endpoint identity and POD-only worker lifetime defaults.

#pragma once

#include "framework/module/module_execution.hpp"

namespace rendering
{

struct SWorkerLink
{
    connections::SToken token;
    services::SClientToken local, remote;

    bool matches(const SWorkerLink& other) const noexcept
    {
        return token.value && (token.value == other.token.value) && (local.value == other.local.value) &&
            (remote.value == other.remote.value);
    }
};

// POD-only peers have no borrowed native objects or link-local retirement work.
struct SPodPeerLifetime
{
    template<typename Domain> void bind(Domain&) noexcept {}
    bool host(const threading::CErasedPodMsg&, bool& handled) noexcept { handled = false; return true; }
    void activate(const SWorkerLink&) noexcept {}
    bool local_quiescent(const SWorkerLink&) const noexcept { return true; }
    bool retired(const SWorkerLink&) noexcept { return true; }
    bool service_local(bool&) noexcept { return true; }
    void invocation_budget(const std::uint64_t) noexcept {}
    std::uint64_t next_wake() const noexcept { return UINT64_MAX; }
    bool external_pending(const connections::SToken) const noexcept { return false; }
    bool handle_external(const connections::SToken, const threading::CErasedPodMsg&, bool& handled) noexcept
    {
        handled = false;
        return true;
    }
};

}   //  namespace rendering
