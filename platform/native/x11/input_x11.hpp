
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    input_x11.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    17 Dec 26
//
//  Private desktop preparation on the window's Host-owned stream.

#pragma once

#include "native/window.hpp"

struct xcb_connection_t;
struct xkb_context;
struct xkb_keymap;
struct xkb_state;

namespace platform::native
{

struct SX11Input
{
    enum class EStep { extensions, version, keyboard, pointer, pointer_info, keyboard_info, selection, map, state };

    EStep step{};
    unsigned sequence{}, xi_selection{}, xkb_selection{};
    bool pending{}, selected{};
    std::uint8_t opcode{}, xkb_event{};
    std::uint16_t pointer{}, keyboard{};
    xkb_context* context{};
    xkb_keymap* keymap{};
    xkb_state* state{};

    //  False means the next reply is still outstanding.
    bool advance(SWindow& window, xcb_connection_t* const connection) noexcept;
    void release() noexcept;
};

}   //  namespace platform::native
