
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    window_state.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    04 Nov 26
//
//  Defines coherent window geometry and close-state snapshots, with atomic Host
//  publication and bounded reads that require no imported Platform function.

#pragma once

#include <atomic>
#include <cstring>
#include <type_traits>
#include <cstdint>

namespace platform::windows
{

//==============================================================================
//  Window state publication
//==============================================================================

enum class EWindowPhase : std::uint32_t { open, close_pending, closing };

enum class EWindowRead : std::uint32_t { success, retry, failed };

enum class EWindowMode : std::uint32_t { unknown, windowed, fullscreen_windowed };

enum class EVisibility : std::uint32_t { unknown, hidden, shown, minimised };

enum class EObservation : std::uint32_t { unknown, no, yes };

enum class EDpiSource : std::uint32_t { default_scale, window };

inline constexpr std::uint32_t k_presentation = 1u, k_geometry = 2u, k_focus = 4u, k_visibility = 8u;
inline constexpr std::uint32_t k_all_interests = k_presentation | k_geometry | k_focus | k_visibility;

struct SWindowObservation
{
    std::uint32_t pixel_width{}, pixel_height{}, extent_valid{};
    std::int32_t origin_x{}, origin_y{};
    std::uint32_t origin_valid{};
    std::uint32_t dpi{ 96u };
    EDpiSource dpi_source{ EDpiSource::default_scale };
    EWindowMode mode{ EWindowMode::unknown };
    EVisibility visibility{ EVisibility::unknown };
    EObservation focus{}, maximised_x{}, maximised_y{};
};

struct SWindowSnapshot : SWindowObservation
{
    std::uint32_t logical_width{}, logical_height{};
    EWindowPhase phase{ EWindowPhase::open };
    std::uint64_t revision{}, presentation_revision{}, close_request{};
    std::uint32_t failure{}, reserved{};

    [[nodiscard]] bool drawable() const noexcept
    {
        return extent_valid && pixel_width && pixel_height && (visibility == EVisibility::shown);
    }
};
static_assert(sizeof(SWindowSnapshot) == 96u);
static_assert(std::is_trivially_copyable_v<SWindowSnapshot>);

class CWindowPublication
{
public:
    [[nodiscard]] bool publish(SWindowSnapshot& snapshot, const bool presentation) noexcept;
    [[nodiscard]] EWindowRead read(SWindowSnapshot& snapshot) const noexcept;

private:
    friend struct SWindowTestAccess;
    static constexpr std::size_t k_count = sizeof(SWindowSnapshot) / sizeof(std::uint64_t);
    //  One Host writer. Even sequences encode twice the public revision.
    //  Atomic words prevent data races even when a reader retries on Win32.
    alignas(8) std::atomic<std::uint64_t> m_revision{};
    alignas(8) std::atomic<std::uint64_t> m_words[k_count]{};
};
static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
static_assert(alignof(CWindowPublication) >= 8u);
static_assert(sizeof(CWindowPublication) == 104u);

inline bool CWindowPublication::publish(SWindowSnapshot& snapshot, const bool presentation) noexcept
{
    const std::uint64_t previous = m_revision.load();
    if (previous >= (UINT64_MAX - 2u)) return false;
    const std::uint64_t next = previous + 2u;
    const bool terminal = next == (UINT64_MAX - 1u);
    snapshot.revision = next >> 1u;
    if (presentation || !previous) snapshot.presentation_revision = snapshot.revision;
    if (terminal)
    {
        snapshot.phase = EWindowPhase::closing;
        snapshot.failure = UINT32_MAX;
    }
    std::uint64_t words[k_count];
    std::memcpy(words, &snapshot, sizeof(snapshot));
    m_revision.store(previous + 1u);
    for (std::size_t i = 0u; i < k_count; ++i) m_words[i].store(words[i]);
    m_revision.store(next);
    return !terminal;
}

inline EWindowRead CWindowPublication::read(SWindowSnapshot& snapshot) const noexcept
{
    for (std::uint32_t attempt = 0u; attempt < 4u; ++attempt)
    {
        const std::uint64_t revision = m_revision.load();
        if (!revision || (revision & 1u))
        {
            continue;
        }
        std::uint64_t words[k_count];
        for (std::size_t i = 0u; i < k_count; ++i) words[i] = m_words[i].load();
        if (revision != m_revision.load()) continue;
        std::memcpy(static_cast<void*>(&snapshot), words, sizeof(snapshot));
        return snapshot.failure ? EWindowRead::failed : EWindowRead::success;
    }
    return EWindowRead::retry;
}

static_assert(std::atomic<std::uint32_t>::is_always_lock_free);

//==============================================================================
//  Window availability publication
//==============================================================================

enum class EWindowAvailability : std::uint32_t { no_window, preparing, ready, closing, unavailable };

struct SWindowAvailabilitySnapshot
{
    std::uint64_t revision{}, provider{}, window{};
    EWindowAvailability state{ EWindowAvailability::no_window };
    std::uint32_t failure{};
};

//  Provider-scoped observation survives native window retirement and replacement.
//  All shared words, including both halves of identities, are atomic on Win32.
class CWindowAvailabilityPublication final
{
public:
    [[nodiscard]] bool publish(const SWindowAvailabilitySnapshot& value) noexcept
    {
        const std::uint32_t previous = m_sequence.load();
        if (previous == 0xfffffffeu) return false;
        const bool terminal = previous == 0xfffffffcu;
        m_sequence.store(previous + 1u);
        m_words[0].store(static_cast<std::uint32_t>(value.revision));
        m_words[1].store(static_cast<std::uint32_t>(value.revision >> 32u));
        m_words[2].store(static_cast<std::uint32_t>(value.provider));
        m_words[3].store(static_cast<std::uint32_t>(value.provider >> 32u));
        m_words[4].store(static_cast<std::uint32_t>(value.window));
        m_words[5].store(static_cast<std::uint32_t>(value.window >> 32u));
        m_words[6].store(static_cast<std::uint32_t>(terminal ? EWindowAvailability::unavailable : value.state));
        m_words[7].store(terminal ? UINT32_MAX : value.failure);
        m_sequence.store(previous + 2u);
        return !terminal;
    }
    [[nodiscard]] EWindowRead read(SWindowAvailabilitySnapshot& value) const noexcept
    {
        for (std::uint32_t attempt = 0u; attempt < 4u; ++attempt)
        {
            const std::uint32_t before = m_sequence.load();
            if (!before || (before & 1u))
            {
                continue;
            }
            SWindowAvailabilitySnapshot candidate;
            candidate.revision = m_words[0].load() | (static_cast<std::uint64_t>(m_words[1].load()) << 32u);
            candidate.provider = m_words[2].load() | (static_cast<std::uint64_t>(m_words[3].load()) << 32u);
            candidate.window = m_words[4].load() | (static_cast<std::uint64_t>(m_words[5].load()) << 32u);
            candidate.state = static_cast<EWindowAvailability>(m_words[6].load());
            candidate.failure = m_words[7].load();
            if (before != m_sequence.load()) continue;
            value = candidate;
            return candidate.failure ? EWindowRead::failed : EWindowRead::success;
        }
        return EWindowRead::retry;
    }

private:
    friend struct SWindowAvailabilityTestAccess;
    std::atomic<std::uint32_t> m_sequence{};
    std::atomic<std::uint32_t> m_words[8]{};
};

static_assert(sizeof(SWindowAvailabilitySnapshot) == 32u);

}   //  namespace platform::windows
