
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    evdev.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    19 Dec 26
//
//  Linux controller system calls and evidence retained for layout selection.

#pragma once

#include "platform/platform_defines.hpp"
#if MV_PLATFORM_LINUX
#include "native/controllers.hpp"
#include <ctime>
#include <dirent.h>
#include <linux/input.h>
#include <poll.h>
#include <sys/stat.h>

namespace platform::native
{

//  Controlled tests supply the calls below discovery and report decoding.
//  No evdev or filesystem types cross the adapter boundary.
struct SEvdevApi
{
    DIR* (*open_directory)(const char* const);
    dirent* (*next)(DIR* const);
    int (*close_directory)(DIR* const);
    int (*status)(const char* const, struct stat* const);
    int (*opened)(const int, struct stat* const);
    int (*open)(const char* const, const int);
    int (*close)(const int);
    ssize_t (*read)(const int, void* const, const std::size_t);
    ssize_t (*link)(const char* const, char* const, const std::size_t);
    int (*query)(const int, const unsigned long, void* const);
    int (*poll)(pollfd* const, const nfds_t, const int);
    int (*time)(const clockid_t, timespec* const);
};

template<unsigned Count>
struct TEvdevBits
{
    static constexpr unsigned k_shift = (sizeof(unsigned long) == 8u) ? 6u : 5u;
    static constexpr unsigned k_mask = (1u << k_shift) - 1u;
    unsigned long words[(Count + k_mask) >> k_shift]{};

    [[nodiscard]] bool has(const unsigned code) const noexcept
    {
        return (code < Count) && (words[code >> k_shift] & (1ul << (code & k_mask)));
    }
    void set(const unsigned code, const bool down) noexcept
    {
        if (code >= Count) return;
        const unsigned long bit = 1ul << (code & k_mask);
        if (down) words[code >> k_shift] |= bit;
        else words[code >> k_shift] &= ~bit;
    }
};

struct SEvdevLayout
{
    unsigned buttons[14]{};
    int centre[ABS_RY + 1]{};
    bool hat{};
};

struct SEvdevValues
{
    TEvdevBits<KEY_CNT> keys;
    int axes[ABS_HAT0Y + 1]{};
};

struct SEvdevBaseline
{
    enum class EStage { drain, first, second, fold, verify };

    EStage stage{ EStage::drain };
    SEvdevValues first, second;
    unsigned query{};
    std::uint64_t time{};
};

struct SEvdevReports
{
    SEvdevValues current, packet;
    SEvdevBaseline baseline;
    SControllerRequest request;
    input_event events[32]{};
    unsigned next{}, count{};
    std::uint64_t ordinal{}, last_report{}, recovery_start{};
    bool partial{}, reset{}, recovering{}, stalled{};
};

struct SEvdevClock
{
    std::uint64_t last{};
    bool reset{}, failed{};
};

struct SEvdevDevice
{
    int fd{ -1 };
    unsigned event{};
    struct stat node{};
    input_id id{};
    char driver[64]{};
    TEvdevBits<KEY_CNT> keys;
    TEvdevBits<ABS_CNT> axes;
    input_absinfo ranges[ABS_HAT0Y + 1]{};
    SEvdevLayout layout;
    SEvdevReports reports;
    SControllerInfo info;
    bool seen{};
};

[[nodiscard]] bool initialise_evdev(SControllers& source, const SEvdevApi& api) noexcept;
[[nodiscard]] int evdev_status(const SEvdevApi& api, const unsigned event, struct stat& node) noexcept;
[[nodiscard]] bool same_evdev_node(const struct stat& first, const struct stat& second) noexcept;
[[nodiscard]] int evdev_candidate(const SEvdevApi& api, const SEvdevDevice& device, bool& candidate) noexcept;
[[nodiscard]] int open_evdev(const SEvdevApi& api, SEvdevDevice& device) noexcept;
[[nodiscard]] int identify_evdev(const SEvdevApi& api, SEvdevDevice& device) noexcept;
[[nodiscard]] bool select_evdev_layout(SEvdevDevice& device) noexcept;
[[nodiscard]] bool evdev_axis(const SEvdevLayout& layout, const unsigned code) noexcept;
void map_evdev(const SEvdevDevice& device, SControllerReading& reading) noexcept;
void sample_evdev_clock(const SEvdevApi& api, SEvdevClock& clock) noexcept;
void invalidate_evdev(SEvdevReports& reports) noexcept;
[[nodiscard]] int sample_evdev_open(const SEvdevApi& api, SEvdevDevice& device) noexcept;
[[nodiscard]] EControllerRead read_evdev(const SEvdevApi& api, SEvdevClock& clock, SEvdevDevice& device,
    const bool baseline, SControllerReading& reading, SControllers& source) noexcept;

}   //  namespace platform::native
#endif
