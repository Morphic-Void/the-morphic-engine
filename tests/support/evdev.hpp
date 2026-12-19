
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    evdev.hpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    19 Dec 26
//
//  Controlled Linux calls for the production controller adapter. No device I/O.

#pragma once

#include "platform/platform_defines.hpp"
#if MV_PLATFORM_LINUX
#include "platform/native/evdev/evdev.hpp"
#include "tests/support/test_context.hpp"
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <sys/sysmacros.h>

namespace tests
{

struct SEvdevNode
{
    const char* key_bits{ "7cdb000000000000 0 0 0 0\n" };
    const char* name{ "Xbox pad" };
    const char* driver{ "../../../drivers/xpad" };
    input_id id{ BUS_USB, 0x045e, 0x0b12, 1u };
    unsigned long buttons{ 0x7cdb000000000000ul }, axes{ 0x3003ful };
    int metadata_error{}, open_error{}, clock_error{}, range_error{};
    unsigned incarnation{};
    unsigned attempts{}, opens{}, closes{}, clocks{}, ranges{};
    short events{};
    bool absent{}, omit{}, mismatch{}, wrong_device{}, active{};
};

struct SEvdevCalls
{
    explicit SEvdevCalls(TTestContext& tests) noexcept : ctx{ tests }
    {
        current = this;
        adapter.initialise = &initialise;
    }
    SEvdevCalls(const SEvdevCalls&) = delete;
    SEvdevCalls& operator=(const SEvdevCalls&) = delete;
    ~SEvdevCalls() noexcept
    {
        TEST_EXPECT(ctx, (!directory && !attribute && (directories == closed)));
        for (const SEvdevNode& node : nodes)
        {
            TEST_EXPECT(ctx, (!node.active && (node.opens == node.closes)));
        }
        current = nullptr;
    }

    static constexpr unsigned k_nodes = platform::input::k_device_capacity + 1u;
    static constexpr int k_attribute = 100;
    static inline thread_local SEvdevCalls* current{};
    TTestContext& ctx;
    platform::native::SControllerAdapter adapter{ platform::native::controller_adapter() };
    SEvdevNode nodes[k_nodes];
    dirent entry{};
    char number[32]{};
    const char* attribute{};
    unsigned count{}, cursor{}, attempts{}, directories{}, closed{}, reads{};
    int directory_error{}, next_error{};
    unsigned interrupted{}, poll_interrupts{}, range_interrupts{};
    std::uint64_t* advance_on_keys{};
    bool directory{}, disconnect_at_end{};

    static int failure(const int error) noexcept
    {
        errno = error;
        return -1;
    }
    static DIR* open_directory(const char* const path) noexcept
    {
        SEvdevCalls& self = *current;
        TEST_EXPECT(self.ctx, (!self.directory && !std::strcmp(path, "/dev/input")));
        ++self.attempts;
        if (self.directory_error)
        {
            errno = self.directory_error;
            return nullptr;
        }
        ++self.directories;
        self.directory = true;
        self.cursor = 0u;
        return reinterpret_cast<DIR*>(&self);
    }
    static dirent* next(DIR* const directory) noexcept
    {
        SEvdevCalls& self = *current;
        TEST_EXPECT(self.ctx, (self.directory && (directory == reinterpret_cast<DIR*>(&self))));
        ++self.reads;
        if (self.interrupted)
        {
            --self.interrupted;
            errno = EINTR;
            return nullptr;
        }
        while (self.cursor < self.count)
        {
            const unsigned index = self.cursor++;
            if (self.nodes[index].omit) continue;
            std::snprintf(self.entry.d_name, sizeof(self.entry.d_name), "event%u", index);
            return &self.entry;
        }
        if (self.disconnect_at_end)
        {
            self.disconnect_at_end = false;
            self.nodes[0].events = POLLHUP;
            self.nodes[0].absent = true;
        }
        errno = self.next_error;
        return nullptr;
    }
    static int close_directory(DIR* const directory) noexcept
    {
        SEvdevCalls& self = *current;
        TEST_EXPECT(self.ctx, (self.directory && (directory == reinterpret_cast<DIR*>(&self))));
        self.directory = false;
        ++self.closed;
        return 0;
    }
    static int status(const char* const path, struct stat* const node) noexcept
    {
        unsigned index{};
        if ((std::sscanf(path, "/dev/input/event%u", &index) != 1) || (index >= current->count) ||
            current->nodes[index].absent)
        {
            return failure(ENOENT);
        }
        node->st_ino = (1000u + index) + current->nodes[index].incarnation;
        node->st_mode = S_IFCHR;
        node->st_rdev = makedev(13u, (64u + index));
        return 0;
    }
    static int opened(const int fd, struct stat* const node) noexcept
    {
        TEST_EXPECT(current->ctx, current->nodes[fd].active);
        node->st_ino = (1000u + fd) + current->nodes[fd].incarnation;
        node->st_mode = current->nodes[fd].mismatch ? S_IFREG : S_IFCHR;
        node->st_rdev = makedev(13u, (64u + fd));
        return 0;
    }
    static int open(const char* const path, const int flags) noexcept
    {
        SEvdevCalls& self = *current;
        TEST_EXPECT(self.ctx, (flags == (O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW)));
        unsigned index{};
        char suffix[64]{};
        if ((std::sscanf(path, "/sys/class/input/event%u/%63s", &index, suffix) == 2) && (index < self.count))
        {
            TEST_EXPECT(self.ctx, !self.attribute);
            const SEvdevNode& node = self.nodes[index];
            if (!std::strcmp(suffix, "dev"))
            {
                std::snprintf(self.number, sizeof(self.number), "13:%u\n", ((node.wrong_device ? 65u : 64u) + index));
                self.attribute = self.number;
            }
            else
            {
                TEST_EXPECT(self.ctx, !std::strcmp(suffix, "device/capabilities/key"));
                if (node.metadata_error)
                {
                    return failure(node.metadata_error);
                }
                self.attribute = node.key_bits;
                if (self.advance_on_keys)
                {
                    *self.advance_on_keys += 250000u;
                    self.advance_on_keys = nullptr;
                }
            }
            return k_attribute;
        }
        if ((std::sscanf(path, "/dev/input/event%u", &index) != 1) || (index >= self.count))
        {
            TEST_EXPECT(self.ctx, false);
            return failure(ENOENT);
        }
        SEvdevNode& node = self.nodes[index];
        ++node.attempts;
        if (node.open_error)
        {
            return failure(node.open_error);
        }
        TEST_EXPECT(self.ctx, !node.active);
        node.active = true;
        ++node.opens;
        return static_cast<int>(index); //  Including fd zero, reused on replacement.
    }
    static int close(const int fd) noexcept
    {
        if (fd == k_attribute)
        {
            TEST_EXPECT(current->ctx, current->attribute);
            current->attribute = nullptr;
            return 0;
        }
        SEvdevNode& node = current->nodes[fd];
        TEST_EXPECT(current->ctx, node.active);
        ++node.closes;
        node.active = false;
        node.events = 0;
        return 0;
    }
    static ssize_t read(const int fd, void* const target, const std::size_t capacity) noexcept
    {
        if ((fd != k_attribute) || !current->attribute)
        {
            TEST_EXPECT(current->ctx, false);
            return failure(EIO);
        }
        const std::size_t length = std::strlen(current->attribute);
        if (length > capacity) return failure(EOVERFLOW);
        std::memcpy(target, current->attribute, length);
        return static_cast<ssize_t>(length);
    }
    static ssize_t link(const char* const path, char* const target, const std::size_t capacity) noexcept
    {
        unsigned index{};
        char suffix[64]{};
        if ((std::sscanf(path, "/sys/class/input/event%u/%63s", &index, suffix) != 2) ||
            (index >= current->count) || std::strcmp(suffix, "device/device/driver"))
        {
            TEST_EXPECT(current->ctx, false);
            return failure(ENOENT);
        }
        const char* const driver = current->nodes[index].driver;
        if (!driver) return failure(ENOENT);
        const std::size_t length = std::strlen(driver);
        if (length > capacity) return failure(EOVERFLOW);
        std::memcpy(target, driver, length);
        return static_cast<ssize_t>(length);
    }
    static int query(const int fd, const unsigned long request, void* const target) noexcept
    {
        SEvdevNode& node = current->nodes[fd];
        TEST_EXPECT(current->ctx, node.active);
        if (request == EVIOCSCLOCKID)
        {
            TEST_EXPECT(current->ctx, (*static_cast<const int*>(target) == CLOCK_MONOTONIC));
            ++node.clocks;
            return node.clock_error ? failure(node.clock_error) : 0;
        }
        TEST_EXPECT(current->ctx, (node.clocks == node.opens));
        if (request == EVIOCGID) *static_cast<input_id*>(target) = node.id;
        else if (request == EVIOCGNAME(64u))
        {
            std::strncpy(static_cast<char*>(target), node.name, 64u);
            return 64;
        }
        else if (request == EVIOCGBIT(EV_KEY, (KEY_CNT >> 3u)))
        {
            static_cast<platform::native::TEvdevBits<KEY_CNT>*>(target)->words[4] = node.buttons;
            return KEY_CNT >> 3u;
        }
        else if (request == EVIOCGBIT(EV_ABS, (ABS_CNT >> 3u)))
        {
            static_cast<platform::native::TEvdevBits<ABS_CNT>*>(target)->words[0] = node.axes;
            return ABS_CNT >> 3u;
        }
        else if ((request >= EVIOCGABS(0)) && (request <= EVIOCGABS(ABS_HAT0Y)))
        {
            if (current->range_interrupts)
            {
                --current->range_interrupts;
                return failure(EINTR);
            }
            if (node.range_error)
            {
                return failure(node.range_error);
            }
            const unsigned axis = request - EVIOCGABS(0);
            TEST_EXPECT(current->ctx, (node.axes & (1ul << axis)));
            ++node.ranges;
            input_absinfo& range = *static_cast<input_absinfo*>(target);
            if (axis >= ABS_HAT0X) range = { 0, -1, 1 };
            else if ((axis == ABS_Z) || (axis == ABS_RZ)) range = { 0, 0, 1023 };
            else range = { 0, -32768, 32767 };
        }
        else
        {
            TEST_EXPECT(current->ctx, false);
            return failure(EINVAL);
        }
        return 0;
    }
    static int poll(pollfd* const files, const nfds_t count, const int timeout) noexcept
    {
        TEST_EXPECT(current->ctx, !timeout);
        if (current->poll_interrupts)
        {
            --current->poll_interrupts;
            return failure(EINTR);
        }
        int ready = 0;
        for (nfds_t i = 0u; i < count; ++i)
        {
            if (files[i].fd < 0) continue;
            const SEvdevNode& node = current->nodes[files[i].fd];
            TEST_EXPECT(current->ctx, node.active);
            files[i].revents = node.events;
            if (node.events) ++ready;
        }
        return ready;
    }
    static bool initialise(platform::native::SControllers& source) noexcept
    {
        const platform::native::SEvdevApi api{ &open_directory, &next, &close_directory, &status,
            &opened, &open, &close, &read, &link, &query, &poll };
        return platform::native::initialise_evdev(source, api);
    }
};

}   //  namespace tests
#endif
