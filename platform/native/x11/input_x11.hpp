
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
struct xkb_compose_state;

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

enum class ECommit { ready, malformed, overflow };

struct SX11Commit
{
    char bytes[257]{};
    std::uint32_t scalars[256]{};
    unsigned count{}, next{};
    std::uint64_t epoch{};

    [[nodiscard]] ECommit validate(const int length, const std::uint64_t target) noexcept;
    [[nodiscard]] bool pending() const noexcept { return next < count; }
};

struct SX11Keyboard
{
    xkb_state* translation{};
    xkb_compose_state* compose{};
    std::uint8_t positions[256]{}, codes[runtime::input_control::k_either_shift]{}, held[32]{};
    std::uint32_t group{}, shortcuts{};
    std::uint64_t text_epoch{};
    SX11Commit commit;

    void prepare_compose(xkb_context* const context) noexcept;
    //  Take ownership of the server state and rebuild its physical lookup.
    bool install(xkb_state* const next, bool& changed) noexcept;
    [[nodiscard]] bool depressed(const unsigned key) const noexcept;
    void reset(const std::uint64_t epoch) noexcept;
    void release() noexcept;
    void baseline(SDesktop& desktop, runtime::SInputObservation& observation) const noexcept;
    bool reconcile(SDesktop& desktop, runtime::SDesktopTransaction& transaction) const noexcept;
    void layout(SDesktop& desktop, const unsigned active, runtime::SDesktopTransaction& transaction) noexcept;
    void physical(SDesktop& desktop, const unsigned key, const bool down, const bool repeat,
        runtime::SDesktopTransaction& transaction) noexcept;
    [[nodiscard]] ECommit translate(const unsigned key) noexcept;
};

[[nodiscard]] input::SDesktopState x11_state(const SDesktop& desktop) noexcept;

//==============================================================================
//  Source-specific XI2 scroll classes
//==============================================================================

struct SX11Axis
{
    double increment{};
    std::int32_t integral{};
    std::uint32_t fraction{};
    unsigned number{};
    bool known{}, preferred{};
};

struct SX11Scroll
{
    SX11Axis horizontal, vertical;
};

struct SX11Pointer
{
    enum class EClassPacket { device_changed, pointer_query };

    static constexpr unsigned k_sources = 256u;
    SX11Scroll sources[k_sources]{};

    void gap() noexcept;
    bool classes(const unsigned source, const void* const data, const unsigned count,
        const unsigned words, const bool seed, const EClassPacket packet = EClassPacket::device_changed) noexcept;
    bool initial(const void* const data) noexcept;
    bool hierarchy(const void* const data, const unsigned pointer, const unsigned keyboard, bool& replaced) noexcept;
    bool crossing(const SWindow& window, const void* const data, const unsigned pointer) noexcept;
    void observe(SDesktop& desktop, const void* const data, runtime::SDesktopTransaction& transaction) noexcept;
};

inline constexpr unsigned k_x11_buttons[]{ 1u, 3u, 2u, 8u, 9u };

struct SX11Capture
{
    std::uint16_t device{};
    unsigned ungrab{};

    unsigned begin(SWindow& window, xcb_connection_t* const connection, const std::uint16_t pointer) noexcept;
    unsigned settle(SWindow& window, xcb_connection_t* const connection, const void* const reply) noexcept;
};

struct SX11Input
{
    enum class EStep { extensions, version, keyboard, pointer, pointer_info, keyboard_info, selection, map, state };

    EStep step{};
    unsigned sequence{}, xi_selection{}, xkb_selection{};
    bool pending{}, selected{}, recovering{}, selection_fence{};
    std::uint8_t opcode{}, xkb_event{};
    std::uint16_t pointer{}, keyboard{};
    xkb_context* context{};
    xkb_keymap* keymap{};

    SX11Sample sample;
    SX11Keyboard keys;
    SX11Pointer mouse;

    void replace_pair(SWindow& window, xcb_connection_t* const connection) noexcept;
    void drain(SWindow& window) noexcept;
    bool refresh_keyboard(SWindow& window, xcb_connection_t* const connection) noexcept;

    unsigned begin_sample(xcb_connection_t* const connection, const std::uint32_t client,
        const std::uint64_t epoch, const bool actions, unsigned* const sequences) noexcept;
    bool baseline(SWindow& window, const void* const bitmap_data, const void* const position,
        runtime::SInputObservation& observation) noexcept;
    bool event(SWindow& window, const void* const data, xcb_connection_t* const connection) noexcept;

    //  False means the next reply is still outstanding.
    bool advance(SWindow& window, xcb_connection_t* const connection) noexcept;
    void release() noexcept;
};

}   //  namespace platform::native
