
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    peer_messages.hpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    05 Dec 26
//
//  Controlled operations on one exact Rendering worker connection.

#pragma once

#include <cstdint>

namespace render_worker_tests
{

enum class EWorkStatus : std::uint32_t { success, cancelled, failed };

struct PeerWorkRequest { std::uint32_t value{}; };

struct PeerWorkResult { std::uint32_t value{}; EWorkStatus status{}; };

}   //  namespace render_worker_tests
