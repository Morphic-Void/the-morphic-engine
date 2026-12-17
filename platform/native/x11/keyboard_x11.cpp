
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    keyboard_x11.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    17 Dec 26
//
//  Physical XKB positions, layout interpretation and bounded UTF-8 commits.

#include "platform/platform_defines.hpp"
#if MV_PLATFORM_LINUX
#include "native/x11/input_x11.hpp"
#include "external/SuiteUTF/include/utf_toolkit.h"
#include "debug/macros.hpp"
#include <cstdlib>
#include <cstring>
#include <limits>
#include <xkbcommon/xkbcommon.h>
#include <xkbcommon/xkbcommon-compose.h>

namespace platform::native
{

using namespace runtime::input_control;

//  Indexed by portable control. XKB resolves aliases before we reject
//  collisions, so two positions never share a physical key.
static constexpr const char* k_positions[]{
    nullptr,
    "AC01", "AB05", "AB03", "AC03", "AD03", "AC04", "AC05", "AC06", "AD08", "AC07", "AC08", "AC09", "AB07",
    "AB06", "AD09", "AD10", "AD01", "AD04", "AC02", "AD05", "AD07", "AB04", "AD02", "AB02", "AD06", "AB01",
    "AE01", "AE02", "AE03", "AE04", "AE05", "AE06", "AE07", "AE08", "AE09", "AE10",
    "RTRN", "ESC", "BKSP", "TAB", "SPCE", "AE11", "AE12", "AD11", "AD12", "BKSL", "AC10", "AC11",
    "TLDE", "AB08", "AB09", "AB10", "CAPS",
    "FK01", "FK02", "FK03", "FK04", "FK05", "FK06", "FK07", "FK08", "FK09", "FK10", "FK11", "FK12",
    "PRSC", "SCLK", "PAUS", "INS", "HOME", "PGUP", "DELE", "END", "PGDN", "RGHT", "LEFT", "DOWN", "UP",
    "NMLK", "KPDV", "KPMU", "KPSU", "KPAD", "KPEN",
    "KP1", "KP2", "KP3", "KP4", "KP5", "KP6", "KP7", "KP8", "KP9", "KP0", "KPDL", "LSGT",
    "LCTL", "LFSH", "LALT", "LWIN", "RCTL", "RTSH", "RALT", "RWIN", "MENU"
};
static_assert((sizeof(k_positions) / sizeof(k_positions[0])) == k_either_shift);

static constexpr unsigned k_modifiers[]{ k_left_shift, k_right_shift, k_left_ctrl, k_right_ctrl,
    k_left_alt, k_right_alt, k_left_super, k_right_super, k_alt_graph };

input::SDesktopState x11_state(const SDesktop& desktop) noexcept
{
    input::SDesktopState result;
    for (unsigned i = 0u; i < 9u; ++i)
    {
        if (desktop.known[k_modifiers[i]]) result.modifiers_known |= static_cast<std::uint16_t>(1u << i);
        if (desktop.keys[k_modifiers[i]]) result.modifiers |= static_cast<std::uint16_t>(1u << i);
    }
    for (unsigned i = 0u; i < SDesktop::k_button_slots; ++i)
    {
        if (desktop.buttons_known[i]) result.buttons_known |= static_cast<std::uint8_t>(1u << i);
        if (desktop.buttons[i]) result.buttons |= static_cast<std::uint8_t>(1u << i);
    }
    return result;
}

bool SX11Keyboard::install(xkb_state* const next, bool& changed) noexcept
{
    if (!next) return false;
    xkb_keymap* const map = xkb_state_get_keymap(next);
    std::uint8_t lookup[256]{};
    bool ambiguous[256]{};
    for (unsigned position = k_first_key; position < k_either_shift; ++position)
    {
        const xkb_keycode_t key = xkb_keymap_key_by_name(map, k_positions[position]);
        if ((key < 8u) || (key > 255u))
        {
            continue;
        }
        if (lookup[key]) ambiguous[key] = true;
        lookup[key] = static_cast<std::uint8_t>(position);
    }
    changed = false;
    std::memset(codes, 0, sizeof(codes));
    for (unsigned key = 8u; key < 256u; ++key)
    {
        if (ambiguous[key]) lookup[key] = 0u;
        if (translation && (positions[key] != lookup[key])) changed = true;
        positions[key] = lookup[key];
        if (lookup[key]) codes[lookup[key]] = static_cast<std::uint8_t>(key);
    }
    shortcuts = 0u;
    const char* const names[]{ XKB_MOD_NAME_CTRL, XKB_MOD_NAME_ALT, XKB_MOD_NAME_LOGO };
    for (const char* const name : names)
    {
        const xkb_mod_index_t index = xkb_keymap_mod_get_index(map, name);
        if (index < 32u) shortcuts |= 1u << index;
    }
    xkb_state_unref(translation);
    translation = next;
    reset(text_epoch);
    return true;
}

bool SX11Keyboard::depressed(const unsigned key) const noexcept
{
    return (held[key >> 3u] & (1u << (key & 7u))) != 0u;
}

static bool level_selector(const SX11Keyboard& keys) noexcept
{
    xkb_keymap* const map = xkb_state_get_keymap(keys.translation);
    for (unsigned key = 8u; key < 256u; ++key)
    {
        if (!keys.depressed(key)) continue;
        const xkb_keysym_t* symbols{};
        const xkb_layout_index_t layout = xkb_state_key_get_layout(keys.translation, key);
        if ((layout != XKB_LAYOUT_INVALID) && (xkb_keymap_key_get_syms_by_level(map, key, layout, 0u, &symbols) == 1) &&
            ((*symbols == XKB_KEY_ISO_Level3_Shift) || (*symbols == XKB_KEY_ISO_Level3_Latch) ||
                (*symbols == XKB_KEY_ISO_Level3_Lock) || (*symbols == XKB_KEY_Mode_switch)))
        {
            return true;
        }
    }
    return false;
}

static void modifiers(const SX11Keyboard& keys, SDesktop& desktop) noexcept
{
    for (unsigned i = 0u; i < 4u; ++i)
    {
        const unsigned left = k_modifiers[i << 1u], right = k_modifiers[(i << 1u) + 1u];
        desktop.keys[k_either_shift + i] = desktop.keys[left] || desktop.keys[right];
        desktop.known[k_either_shift + i] = desktop.keys[k_either_shift + i] || (desktop.known[left] && desktop.known[right]);
    }
    desktop.keys[k_alt_graph] = level_selector(keys);
    desktop.known[k_alt_graph] = true;
}

static void positions_from_bitmap(const SX11Keyboard& keys, SDesktop& desktop) noexcept
{
    for (unsigned i = k_first_key; i < k_either_shift; ++i)
    {
        desktop.known[i] = keys.codes[i] != 0u;
        desktop.keys[i] = desktop.known[i] && keys.depressed(keys.codes[i]);
    }
    modifiers(keys, desktop);
}

void SX11Keyboard::baseline(SDesktop& desktop, runtime::SInputObservation& observation) const noexcept
{
    positions_from_bitmap(*this, desktop);
    for (unsigned i = k_first_key; i <= k_last_key; ++i)
    {
        if (desktop.known[i]) observation.controls[observation.count++] = { i, (desktop.keys[i] ? 1.0f : 0.0f) };
    }
}

static void modifier_packet(const SDesktop& desktop, const input::SDesktopState& previous,
    runtime::SDesktopTransaction& transaction) noexcept
{
    const input::SDesktopState current = x11_state(desktop);
    if ((current.modifiers != previous.modifiers) || (current.modifiers_known != previous.modifiers_known))
    {
        input::SActionInputV1& raw = transaction.raw[transaction.raw_count++];
        raw.kind = input::EActionKind::modifiers;
        const input::SModifierInput payload{ current };
        std::memcpy(raw.payload, &payload, sizeof(payload));
    }
}

bool SX11Keyboard::reconcile(SDesktop& desktop, runtime::SDesktopTransaction& transaction) const noexcept
{
    const SDesktop previous = desktop;
    positions_from_bitmap(*this, desktop);
    for (unsigned i = k_first_key; i <= k_last_key; ++i)
    {
        if ((previous.known[i] == desktop.known[i]) && (previous.keys[i] == desktop.keys[i]))
        {
            continue;
        }
        //  Never split a simultaneous modifier change across transactions.
        if (transaction.count == runtime::k_desktop_changes)
        {
            return false;
        }
        const float held_value = desktop.keys[i] ? 1.0f : 0.0f;
        const float value = desktop.known[i] ? held_value : std::numeric_limits<float>::quiet_NaN();
        transaction.controls[transaction.count++] = { i, value, 0.0f, false, true };
    }
    if (transaction.count) modifier_packet(desktop, x11_state(previous), transaction);
    return true;
}

void SX11Keyboard::layout(SDesktop& desktop, const unsigned active, runtime::SDesktopTransaction& transaction) noexcept
{
    group = active;
    reset(text_epoch);
    const input::SDesktopState previous = x11_state(desktop);
    const bool before = desktop.keys[k_alt_graph];
    modifiers(*this, desktop);
    if (before != desktop.keys[k_alt_graph])
    {
        transaction.controls[transaction.count++] = { k_alt_graph, (before ? 0.0f : 1.0f), 0.0f, false, true };
        modifier_packet(desktop, previous, transaction);
    }
}

void SX11Keyboard::physical(SDesktop& desktop, const unsigned key, const bool down, const bool repeat,
    runtime::SDesktopTransaction& transaction) noexcept
{
    if ((key < 8u) || (key > 255u) || (repeat && !depressed(key)))
    {
        return;
    }
    const input::SDesktopState previous = x11_state(desktop);
    const bool selector = desktop.keys[k_alt_graph];
    const std::uint8_t bit = static_cast<std::uint8_t>(1u << (key & 7u));
    if (down) held[key >> 3u] |= bit;
    else held[key >> 3u] &= static_cast<std::uint8_t>(~bit);
    const unsigned code = positions[key];
    if (code)
    {
        desktop.known[code] = true;
        desktop.keys[code] = down;
        transaction.controls[transaction.count++] = { code, (down ? 1.0f : 0.0f), 0.0f, repeat };
    }
    modifiers(*this, desktop);
    if ((code >= k_left_ctrl) && (code <= k_right_super))
    {
        for (unsigned i = k_either_shift; i < k_alt_graph; ++i)
        {
            const float value = desktop.keys[i] ? 1.0f : 0.0f;
            transaction.controls[transaction.count++] = { i, (desktop.known[i] ? value : std::numeric_limits<float>::quiet_NaN()) };
        }
    }
    if (selector != desktop.keys[k_alt_graph])
    {
        transaction.controls[transaction.count++] = { k_alt_graph, (selector ? 0.0f : 1.0f) };
    }
    if (transaction.count) modifier_packet(desktop, previous, transaction);
}

//==============================================================================
//  Committed text
//==============================================================================

void SX11Keyboard::prepare_compose(xkb_context* const context) noexcept
{
    const char* locale = std::getenv("LC_ALL");
    if (!locale || !*locale) locale = std::getenv("LC_CTYPE");
    if (!locale || !*locale) locale = std::getenv("LANG");
    if (!locale || !*locale) locale = "C";
    xkb_compose_table* const table = xkb_compose_table_new_from_locale(context, locale, XKB_COMPOSE_COMPILE_NO_FLAGS);
    if (table)
    {
        compose = xkb_compose_state_new(table, XKB_COMPOSE_STATE_NO_FLAGS);
        xkb_compose_table_unref(table);
    }
    if (!compose) MV_LOG(warning, "Platform X11 Compose unavailable, ordinary text remains enabled");
}

void SX11Keyboard::reset(const std::uint64_t epoch) noexcept
{
    text_epoch = epoch;
    commit.count = commit.next = 0u;
    if (compose) xkb_compose_state_reset(compose);
}

void SX11Keyboard::release() noexcept
{
    xkb_compose_state_unref(compose);
    xkb_state_unref(translation);
    *this = {};
}

ECommit SX11Commit::validate(const int length, const std::uint64_t target) noexcept
{
    count = next = 0u;
    epoch = target;
    if (length < 0) return ECommit::malformed;
    if (static_cast<unsigned>(length) >= sizeof(bytes))
    {
        return ECommit::overflow;
    }
    //  Never publish a prefix of a malformed commit.
    unicode::utf::utf_text text{ static_cast<unsigned>(length), 0u, reinterpret_cast<std::uint8_t*>(bytes) };
    unsigned total{};
    while (text.offset < text.length)
    {
        unicode::unicode_t scalar{};
        std::uint32_t used{};
        const auto errors = unicode::utf::toolkit::decodeUTF8(text, scalar, used, false, false, true);
        if (!used || !errors.is_strict_rune(unicode::utf::toolkit::UTF_SUB_TYPE::UTF8st))
        {
            return ECommit::malformed;
        }
        text.offset += used;
        if ((scalar >= 0x20) && ((scalar < 0x7f) || (scalar >= 0xa0))) scalars[total++] = static_cast<unsigned>(scalar);
    }
    count = total;
    return ECommit::ready;
}

ECommit SX11Keyboard::translate(const unsigned key) noexcept
{
    commit.next = commit.count = 0u;
    const xkb_mod_mask_t active = xkb_state_serialize_mods(translation, XKB_STATE_MODS_EFFECTIVE);
    if (xkb_state_mod_mask_remove_consumed(translation, key, active) & shortcuts)
    {
        reset(text_epoch);
        return ECommit::ready;
    }
    if (compose)
    {
        const xkb_keysym_t symbol = xkb_state_key_get_one_sym(translation, key);
        if ((symbol != XKB_KEY_NoSymbol) && (xkb_compose_state_feed(compose, symbol) == XKB_COMPOSE_FEED_ACCEPTED))
        {
            const xkb_compose_status status = xkb_compose_state_get_status(compose);
            if (status == XKB_COMPOSE_COMPOSING) return ECommit::ready;
            if (status == XKB_COMPOSE_COMPOSED)
            {
                const int size = xkb_compose_state_get_utf8(compose, commit.bytes, sizeof(commit.bytes));
                xkb_compose_state_reset(compose);
                return commit.validate(size, text_epoch);
            }
            if (status == XKB_COMPOSE_CANCELLED) xkb_compose_state_reset(compose);
        }
    }
    const int size = xkb_state_key_get_utf8(translation, key, commit.bytes, sizeof(commit.bytes));
    return commit.validate(size, text_epoch);
}

}   //  namespace platform::native
#endif
