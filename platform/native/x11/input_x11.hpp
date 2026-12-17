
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

//  XCB extends wire sequences to 32 bits. Events bearing the reply's
//  sequence follow it and retain their queue order relative to each other.
[[nodiscard]] constexpr bool x11_before(const unsigned event, const unsigned reply) noexcept
{
    return (event - reply) >= 0x80000000u;
}

[[nodiscard]] constexpr bool x11_yield(const unsigned turn, const std::uint64_t elapsed,
    const std::uint64_t allowance) noexcept
{
    return (turn >= 64u) || (turn && (elapsed >= allowance));
}

struct SX11Focus
{
    bool grabbed{}, stale{};

    bool interrupt(const bool entering, const unsigned mode, const unsigned detail) noexcept;
    [[nodiscard]] bool eligible(const bool focused, const bool visible) const noexcept
    {
        return focused && visible && !grabbed && !stale;
    }
};

struct SX11Sample
{
    std::uint64_t epoch{};
    unsigned keys{}, point{};
    bool actions{}, inconsistent{};

    [[nodiscard]] bool valid(const std::uint64_t current) const noexcept
    {
        return (epoch == current) && !inconsistent;
    }
    void change(const unsigned sequence) noexcept
    {
        if (actions && !x11_before(sequence, keys) && x11_before(sequence, point)) inconsistent = true;
    }
};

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

    SX11Sample sample;
    std::uint8_t held[32]{};

    unsigned begin_sample(xcb_connection_t* const connection, const std::uint32_t client,
        const std::uint64_t epoch, const bool actions, unsigned* const sequences) noexcept;
    bool baseline(SWindow& window, const void* const keys, const void* const position,
        runtime::SInputObservation& observation) noexcept;
    bool event(SWindow& window, const void* const data) noexcept;

    //  False means the next reply is still outstanding.
    bool advance(SWindow& window, xcb_connection_t* const connection) noexcept;
    void release() noexcept;
};

}   //  namespace platform::native
