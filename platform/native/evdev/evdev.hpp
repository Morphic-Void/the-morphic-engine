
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
    SControllerInfo info;
    bool seen{};
};

[[nodiscard]] bool initialise_evdev(SControllers& source, const SEvdevApi& api) noexcept;
[[nodiscard]] int evdev_status(const SEvdevApi& api, const unsigned event, struct stat& node) noexcept;
[[nodiscard]] bool same_evdev_node(const struct stat& first, const struct stat& second) noexcept;
[[nodiscard]] int evdev_candidate(const SEvdevApi& api, const SEvdevDevice& device, bool& candidate) noexcept;
[[nodiscard]] int open_evdev(const SEvdevApi& api, SEvdevDevice& device) noexcept;
[[nodiscard]] int identify_evdev(const SEvdevApi& api, SEvdevDevice& device) noexcept;

}   //  namespace platform::native
#endif
