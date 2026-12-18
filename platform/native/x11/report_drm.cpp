
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    report_drm.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    18 Dec 26
//
//  Follow only the DRM device returned by DRI3. Verify node, bus and
//  connector relationships by directory identity, never by display label.

#include "platform/platform_defines.hpp"
#if MV_PLATFORM_LINUX
#include "native/report.hpp"
#include <cerrno>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

namespace platform::native
{

SDrmDevice inspect_descriptors(const int* const descriptors, const unsigned count) noexcept
{
    SDrmDevice result{};
    if (!descriptors || (count != 1u)) result.error = EPROTO;
    if (!result.error)
    {
        struct stat info{};
        if (fstat(descriptors[0], &info)) result.error = errno;
        else if (!S_ISCHR(info.st_mode)) result.error = ENODEV;
        else result.opened = { major(info.st_rdev), minor(info.st_rdev) };
    }
    if (descriptors)
    {
        for (unsigned i = 0u; i < count; ++i)
        {
            if (descriptors[i] >= 0) close(descriptors[i]);
        }
    }
    return result;
}

struct SFile
{
    SFile(const int base, const char* const path, const int flags = O_DIRECTORY) noexcept :
        fd{ openat(base, path, (O_RDONLY | O_CLOEXEC | flags)) } {}
    SFile(const SFile&) = delete;
    SFile& operator=(const SFile&) = delete;
    ~SFile() noexcept
    {
        if (fd >= 0) close(fd);
    }

    const int fd;
};

static bool same(const int base, const char* const path, const int other, const char* const target) noexcept
{
    struct stat a{}, b{};
    return !fstatat(base, path, &a, 0) && !fstatat(other, target, &b, 0) &&
        (a.st_dev == b.st_dev) && (a.st_ino == b.st_ino);
}

static bool parse(const char* const begin, const char* const end, std::uint32_t& value, const int radix = 10) noexcept
{
    const auto result = std::from_chars(begin, end, value, radix);
    return (result.ec == std::errc{}) && (result.ptr == end);
}

static int attribute(const int base, const char* const name, std::uint32_t& value, std::uint32_t* const second = nullptr) noexcept
{
    const SFile file{ base, name, O_NOFOLLOW };
    if (file.fd < 0) return errno;
    char text[32]{};
    const ssize_t count = read(file.fd, text, sizeof(text));
    if (count < 0) return errno;
    if (!count || (text[count - 1] != '\n'))
    {
        return EPROTO;
    }
    const char* const end = text + count - 1;
    if (!second)
    {
        return parse(text, end, value) ? 0 : EPROTO;
    }
    const auto* const colon = static_cast<const char*>(std::memchr(text, ':', (count - 1)));
    return (colon && parse(text, colon, value) && parse((colon + 1), end, *second)) ? 0 : EPROTO;
}

static void node_path(char (&path)[64], const SDrmNode node) noexcept
{
    std::snprintf(path, sizeof(path), "/sys/dev/char/%u:%u", node.major_number, node.minor_number);
}

static bool node_name(const char* const name, const char* const prefix, std::uint32_t& suffix) noexcept
{
    const std::size_t length = std::strlen(prefix);
    return !std::strncmp(name, prefix, length) && parse((name + length), (name + std::strlen(name)), suffix);
}

// The PCI subsystem and a canonical bus link must point back at this
// exact parent. A PCI-looking suffix alone does not qualify the address.
static int pci_parent(const int base, SDrmDevice& result) noexcept
{
    struct stat bus_info{}, subsystem{};
    if (fstatat(base, "device/subsystem", &subsystem, 0))
    {
        return errno;
    }
    if (stat("/sys/bus/pci", &bus_info))
    {
        return (errno == ENOENT) ? 0 : errno;
    }
    if ((bus_info.st_dev != subsystem.st_dev) || (bus_info.st_ino != subsystem.st_ino))
    {
        return 0;
    }
    char link[512]{};
    const ssize_t size = readlinkat(base, "device", link, sizeof(link));
    if (size < 0) return errno;
    if (size >= static_cast<ssize_t>(sizeof(link)))
    {
        return EOVERFLOW;
    }
    const char* const slash = std::strrchr(link, '/');
    const char* const bdf = slash ? (slash + 1) : link;
    if ((std::strlen(bdf) != 12u) || (bdf[4] != ':') || (bdf[7] != ':') || (bdf[10] != '.') ||
        !parse(bdf, (bdf + 4), result.domain, 16) || !parse((bdf + 5), (bdf + 7), result.bus, 16) ||
        !parse((bdf + 8), (bdf + 10), result.device, 16) || !parse((bdf + 11), (bdf + 12), result.function, 16) ||
        (result.device > 31u) || (result.function > 7u))
    {
        return EPROTO;
    }
    const SFile bus{ AT_FDCWD, "/sys/bus/pci/devices" };
    if (bus.fd < 0) return errno;
    result.pci = same(base, "device", bus.fd, bdf);
    return result.pci ? 0 : ENODEV;
}

// Keep directory walks local and bounded, including entries we ignore.
// The callbacks do no recursive enumeration.
template<typename F>
static int visit(const int base, const char* const path, const unsigned maximum, const F& callback) noexcept
{
    const int fd = openat(base, path, (O_DIRECTORY | O_RDONLY | O_CLOEXEC));
    if (fd < 0) return errno;
    DIR* const directory = fdopendir(fd);
    if (!directory)
    {
        const int error = errno;
        close(fd);
        return error;
    }
    int error{};
    for (unsigned index = 0u; !error; ++index)
    {
        errno = 0;
        const dirent* const entry = readdir(directory);
        if (!entry)
        {
            error = errno;
            break;
        }
        error = (index == maximum) ? EOVERFLOW : callback(fd, entry->d_name);
    }
    closedir(directory);
    return error;
}

SDrmDevice inspect_device(const SDrmNode opened) noexcept
{
    SDrmDevice result{};
    result.opened = opened;
    char path[64]{};
    node_path(path, opened);
    const SFile node{ AT_FDCWD, path };
    if (node.fd < 0) result.error = errno;
    else if (!same(node.fd, "subsystem", AT_FDCWD, "/sys/class/drm")) result.error = ENODEV;
    if (result.error) return result;
    bool matched{};
    result.error = visit(node.fd, "device/drm", reports::k_native_limits.adapters_per_backend,
        [&](const int base, const char* const name) noexcept
    {
        std::uint32_t suffix{};
        const bool primary = node_name(name, "card", suffix);
        if (!primary && !node_name(name, "renderD", suffix))
        {
            return 0;
        }
        SDrmNode& value = primary ? result.primary : result.render;
        if (value.major_number) return EEXIST;
        const SFile sibling{ base, name, O_DIRECTORY | O_NOFOLLOW };
        if (sibling.fd < 0) return errno;
        SDrmNode observed{};
        const int error = attribute(sibling.fd, "dev", observed.major_number, &observed.minor_number);
        if (error) return error;
        node_path(path, observed);
        if (!observed.major_number || !same(sibling.fd, ".", AT_FDCWD, path) ||
            !same(sibling.fd, "device", node.fd, "device") || !same(sibling.fd, "subsystem", node.fd, "subsystem"))
        {
            return ENODEV;
        }
        if (same(sibling.fd, ".", node.fd, ".")) matched = observed == opened;
        value = observed;
        return 0;
    });
    if (!matched && !result.error) result.error = ENODEV;
    if (result.error)
    {
        result.primary = result.render = {};
        return result;
    }
    result.error = pci_parent(node.fd, result);
    return result;
}

SDrmConnector inspect_connector(const SDrmDevice& device, const std::uint32_t id) noexcept
{
    SDrmConnector result{};
    char path[64]{};
    node_path(path, device.primary);
    const SFile card{ AT_FDCWD, path };
    node_path(path, device.opened);
    const SFile source{ AT_FDCWD, path };
    if ((card.fd < 0) || (source.fd < 0) || !same(card.fd, "device", source.fd, "device") ||
        !same(card.fd, "subsystem", AT_FDCWD, "/sys/class/drm"))
    {
        result.error = ENODEV;
        return result;
    }
    result.error = visit(card.fd, ".", (reports::k_native_limits.outputs + 32u),
        [&](const int base, const char* const name) noexcept
    {
        const char* const dash = std::strchr(name, '-');
        std::uint32_t suffix{};
        if (!dash || std::strncmp(name, "card", 4u) || (dash <= (name + 4)) || !parse((name + 4), dash, suffix))
        {
            return 0;
        }
        const SFile connector{ base, name, O_DIRECTORY | O_NOFOLLOW };
        if (connector.fd < 0) return errno;
        if (!same(connector.fd, "device", base, "."))
        {
            return ENODEV;
        }
        std::uint32_t observed{};
        const int error = attribute(connector.fd, "connector_id", observed);
        if (error) return error;
        if (observed != id) return 0;
        if (result.id) return EEXIST;
        result.id = id;
        const char* const last = std::strrchr(name, '-');
        if ((last > (dash + 1)) && parse((last + 1), (name + std::strlen(name)), suffix))
        {
            const std::size_t size = static_cast<std::size_t>(last - dash - 1);
            if (size < sizeof(result.type)) std::memcpy(result.type, (dash + 1), size);
        }
        return 0;
    });
    if (!result.id && !result.error) result.error = ENOENT;
    return result;
}

}   //  namespace platform::native
#endif
