
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    evdev_probe.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    19 Dec 26
//
//  Filter event nodes using sysfs before opening them and verify the live file.

#include "platform/platform_defines.hpp"
#if MV_PLATFORM_LINUX
#include "native/evdev/evdev.hpp"
#include "external/SuiteUTF/include/utf_toolkit.h"
#include <cerrno>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <sys/sysmacros.h>

namespace platform::native
{

static void node_path(char (&path)[64], const unsigned event) noexcept
{
    std::snprintf(path, sizeof(path), "/dev/input/event%u", event);
}

int evdev_status(const SEvdevApi& api, const unsigned event, struct stat& node) noexcept
{
    char path[64];
    node_path(path, event);
    return api.status(path, &node) ? errno : 0;
}

bool same_evdev_node(const struct stat& first, const struct stat& second) noexcept
{
    return S_ISCHR(first.st_mode) && S_ISCHR(second.st_mode) && (first.st_dev == second.st_dev) &&
        (first.st_ino == second.st_ino) && (first.st_rdev == second.st_rdev);
}

//  A missing, unreadable or malformed attribute prevents classification.
//  Reserve EACCES/EPERM for an actual candidate open denied by the system.
static constexpr int k_flags = O_RDONLY | O_CLOEXEC | O_NONBLOCK | O_NOFOLLOW;

static int attribute(const SEvdevApi& api, const unsigned event, const char* const name,
    char (&text)[512]) noexcept
{
    char path[128];
    std::snprintf(path, sizeof(path), "/sys/class/input/event%u/%s", event, name);
    const int fd = api.open(path, k_flags);
    if (fd < 0) return (errno == EINTR) ? EINTR : ENODATA;
    const ssize_t count = api.read(fd, text, sizeof(text));
    const int error = errno;
    (void)api.close(fd);
    if ((count < 0) && (error == EINTR))
    {
        return EINTR;
    }
    if ((count < 2) || (text[count - 1] != '\n') || std::memchr(text, 0, count))
    {
        return ENODATA;
    }
    text[count - 1] = 0;
    return 0;
}

static bool gamepad(const TEvdevBits<KEY_CNT>& keys) noexcept
{
    for (unsigned code = KEY_ESC; code <= KEY_KPDOT; ++code)
    {
        if (keys.has(code)) return false;
    }
    for (unsigned code = BTN_MOUSE; code <= BTN_TASK; ++code)
    {
        if (keys.has(code)) return false;
    }
    for (unsigned code = BTN_DIGI; code <= BTN_TOOL_QUADTAP; ++code)
    {
        if (keys.has(code)) return false;
    }
    for (unsigned code = BTN_GAMEPAD; code <= BTN_THUMBR; ++code)
    {
        if (keys.has(code)) return true;
    }
    return false;
}

int evdev_candidate(const SEvdevApi& api, const SEvdevDevice& device, bool& candidate) noexcept
{
    candidate = false;
    char text[512];
    int error = attribute(api, device.event, "dev", text);
    if (error) return error;
    char expected[32];
    std::snprintf(expected, sizeof(expected), "%u:%u", major(device.node.st_rdev), minor(device.node.st_rdev));
    if (std::strcmp(text, expected)) return ENODATA;

    error = attribute(api, device.event, "device/capabilities/key", text);
    if (error) return error;

    //  sysfs prints native words most significant first, omitting leading zeroes.
    TEvdevBits<KEY_CNT> keys;
    const char* end = text + std::strlen(text);
    for (unsigned long& word : keys.words)
    {
        const char* begin = end;
        while ((begin > text) && (begin[-1] != ' ')) --begin;
        const auto parsed = std::from_chars(begin, end, word, 16);
        if ((parsed.ec != std::errc{}) || (parsed.ptr != end))
        {
            return ENODATA;
        }
        if (begin == text)
        {
            candidate = gamepad(keys);
            return 0;
        }
        end = begin - 1;
    }
    return ENODATA;
}

int open_evdev(const SEvdevApi& api, SEvdevDevice& device) noexcept
{
    char path[64];
    node_path(path, device.event);
    if (device.fd < 0)
    {
        //  A pump may end after classification. Do not open a replacement
        //  using its predecessor's evidence, even if the number was reused.
        struct stat current{};
        if (api.status(path, &current))
        {
            return (errno == EINTR) ? EINTR : ENODATA;
        }
        if (!same_evdev_node(device.node, current))
        {
            return ESTALE;
        }
        device.fd = api.open(path, k_flags);
        if (device.fd < 0) return errno;
    }
    struct stat opened{};
    if (api.opened(device.fd, &opened)) return errno;
    if (!same_evdev_node(device.node, opened))
    {
        return ESTALE;
    }
    int clock = CLOCK_MONOTONIC;
    if (api.query(device.fd, EVIOCSCLOCKID, &clock) < 0)
    {
        return errno;
    }
    return 0;
}

static int read_name(const SEvdevApi& api, SEvdevDevice& device) noexcept
{
    std::memset(device.info.name, 0, sizeof(device.info.name));
    char bytes[sizeof(device.info.name)]{};
    if (api.query(device.fd, EVIOCGNAME(sizeof(bytes)), bytes) < 0)
    {
        return (errno == ENOENT) ? 0 : errno;
    }
    bytes[sizeof(bytes) - 1u] = 0;
    unicode::utf::utf_text text{ static_cast<unsigned>(std::strlen(bytes)), 0u, reinterpret_cast<std::uint8_t*>(bytes) };
    while (text.offset < text.length)
    {
        unicode::unicode_t scalar{};
        unsigned used{};
        const auto errors = unicode::utf::toolkit::decodeUTF8(text, scalar, used, false, false, true);
        if (!used || !errors.is_strict_rune(unicode::utf::toolkit::UTF_SUB_TYPE::UTF8st) ||
            (scalar < 0x20) || ((scalar >= 0x7f) && (scalar < 0xa0)))
        {
            break;
        }
        text.offset += used;
    }
    std::memcpy(device.info.name, bytes, text.offset);
    return 0;
}

int identify_evdev(const SEvdevApi& api, SEvdevDevice& device) noexcept
{
    if ((api.query(device.fd, EVIOCGID, &device.id) < 0) ||
        (api.query(device.fd, EVIOCGBIT(EV_KEY, sizeof(device.keys)), &device.keys) < 0) ||
        (api.query(device.fd, EVIOCGBIT(EV_ABS, sizeof(device.axes)), &device.axes) < 0))
    {
        return errno;
    }
    if (!gamepad(device.keys)) return ESTALE;
    device.info.vendor = device.id.vendor;
    device.info.product = device.id.product;
    const int error = read_name(api, device);
    if (error) return error;

    //  A readable virtual pad need not have a parent driver. Unknown drivers
    //  cannot establish a layout, even when the reported product IDs match.
    char path[128], link[512]{};
    std::snprintf(path, sizeof(path), "/sys/class/input/event%u/device/device/driver", device.event);
    const ssize_t size = api.link(path, link, sizeof(link));
    if (size < 0)
    {
        if (errno == ENOENT) return 0;
        return (errno == EINTR) ? EINTR : ENODATA;
    }
    if (!size || (size >= static_cast<ssize_t>(sizeof(link))))
    {
        return ENODATA;
    }
    const char* const slash = std::strrchr(link, '/');
    const char* const name = slash ? (slash + 1) : link;
    const std::size_t length = std::strlen(name);
    if (!length || (length >= sizeof(device.driver)))
    {
        return ENODATA;
    }
    std::memcpy(device.driver, name, length);
    return 0;
}

}   //  namespace platform::native
#endif
