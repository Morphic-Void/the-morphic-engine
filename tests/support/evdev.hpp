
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
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <sys/sysmacros.h>
#include <vector>

namespace tests
{

struct SEvdevNode
{
    SEvdevNode() noexcept
    {
        for (const unsigned code : { ABS_X, ABS_Y, ABS_RX, ABS_RY })
        {
            absolute[code] = { 0, -32768, 32767 };
        }
        absolute[ABS_Z] = absolute[ABS_RZ] = { 0, 0, 1023 };
        absolute[ABS_HAT0X] = absolute[ABS_HAT0Y] = { 0, -1, 1 };
    }
    void dualsense() noexcept
    {
        driver = "../../../drivers/playstation";
        id = { BUS_USB, 0x054c, 0x0ce6, 1u };
        for (const unsigned code : { ABS_X, ABS_Y, ABS_RX, ABS_RY })
        {
            absolute[code] = { 128, 0, 255 };
        }
        absolute[ABS_Z] = absolute[ABS_RZ] = { 0, 0, 255 };
    }
    void event(const std::uint16_t type, const std::uint16_t code, const int value)
    {
        input_event input{};
        input.type = type;
        input.code = code;
        input.value = value;
        events_in.push_back(input);
        if ((type == EV_KEY) && (value != 2)) held.set(code, (value != 0));
        if ((type == EV_ABS) && (code <= ABS_HAT0Y)) absolute[code].value = value;
    }
    void report(const std::int64_t seconds = 10, const std::int64_t micros = 0)
    {
        event(EV_SYN, SYN_REPORT, 0);
        events_in.back().input_event_sec = seconds;
        events_in.back().input_event_usec = micros;
    }

    const char* key_bits{ "7cdb000000000000 0 0 0 0\n" };
    const char* name{ "Xbox pad" };
    const char* driver{ "../../../drivers/xpad" };
    input_id id{ BUS_USB, 0x045e, 0x0b12, 1u };
    unsigned long buttons{ 0x7cdb000000000000ul }, axes{ 0x3003ful };
    unsigned long dpad{};
    input_absinfo absolute[ABS_HAT0Y + 1]{};
    platform::native::TEvdevBits<KEY_CNT> held;
    std::vector<input_event> events_in;
    void (*before_read)(SEvdevNode&){};
    void (*before_keys)(SEvdevNode&){};
    void (*after_axis)(SEvdevNode&, const unsigned){};
    unsigned reads{}, flushed{};
    int key_bytes{ KEY_CNT >> 3u };
    bool flush_keys{};
    unsigned read_limit{ 32u }, event_reads{}, samples{}, read_interrupts{};
    int metadata_error{}, open_error{}, clock_error{}, range_error{}, read_error{};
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
    std::uint64_t* advance_on_read{};
    std::uint64_t* advance_on_query{};
    timespec now{ 10, 50000000 };
    bool native_time{};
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
        node.events_in.clear();
        return 0;
    }
    static ssize_t read(const int fd, void* const target, const std::size_t capacity) noexcept
    {
        if (fd != k_attribute)
        {
            SEvdevNode& node = current->nodes[fd];
            TEST_EXPECT(current->ctx, node.active);
            ++node.reads;
            if (current->advance_on_read) *current->advance_on_read += 500000u;
            if (node.before_read) node.before_read(node);
            if (node.read_error)
            {
                return failure(node.read_error);
            }
            if (node.read_interrupts)
            {
                --node.read_interrupts;
                return failure(EINTR);
            }
            if (node.events_in.empty())
            {
                return failure(EAGAIN);
            }
            std::size_t count = node.events_in.size();
            if (count > node.read_limit) count = node.read_limit;
            if (count > (capacity / sizeof(input_event))) count = capacity / sizeof(input_event);
            const std::size_t bytes = count * sizeof(input_event);
            std::memcpy(target, node.events_in.data(), bytes);
            node.events_in.erase(node.events_in.begin(), (node.events_in.begin() + count));
            ++node.event_reads;
            return static_cast<ssize_t>(bytes);
        }
        if (!current->attribute)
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
            auto& keys = *static_cast<platform::native::TEvdevBits<KEY_CNT>*>(target);
            keys.words[4] = node.buttons;
            keys.words[8] = node.dpad;
            return KEY_CNT >> 3u;
        }
        else if (request == EVIOCGKEY(KEY_CNT >> 3u))
        {
            if (current->advance_on_query) *current->advance_on_query += 500000u;
            ++node.samples;
            if (node.before_keys) node.before_keys(node);
            if (node.flush_keys)
            {
                std::vector<input_event>& events = node.events_in;
                const auto first = std::remove_if(events.begin(), events.end(),
                    [](const input_event& event) { return event.type == EV_KEY; });
                node.flushed += static_cast<unsigned>(events.end() - first);
                events.erase(first, events.end());
            }
            *static_cast<platform::native::TEvdevBits<KEY_CNT>*>(target) = node.held;
            return node.key_bytes;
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
            if (current->advance_on_query) *current->advance_on_query += 500000u;
            ++node.ranges;
            *static_cast<input_absinfo*>(target) = node.absolute[axis];
            if (node.after_axis) node.after_axis(node, axis);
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
    static int time(const clockid_t clock, timespec* const value) noexcept
    {
        TEST_EXPECT(current->ctx, (clock == CLOCK_MONOTONIC));
        if (current->native_time)
        {
            return ::clock_gettime(clock, value);
        }
        *value = current->now;
        return 0;
    }
    static bool initialise(platform::native::SControllers& source) noexcept
    {
        const platform::native::SEvdevApi api{ &open_directory, &next, &close_directory, &status,
            &opened, &open, &close, &read, &link, &query, &poll, &time };
        return platform::native::initialise_evdev(source, api);
    }
};

}   //  namespace tests
#endif
