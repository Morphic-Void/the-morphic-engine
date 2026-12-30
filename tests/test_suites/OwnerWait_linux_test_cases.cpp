
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File: OwnerWait_linux_test_cases.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date: 16 Dec 26
//
//  Linux owner-wait boundaries and failures in separately bounded processes.

#include "tests/test_suites/HostWait_test_cases.hpp"

#if MV_PLATFORM_LINUX
#include "platform/threading/owner_wait.hpp"
#include "threading/CNotification.hpp"
#include "framework/system/system_ids.hpp"
#include "framework/threading/CThreadResources.hpp"
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/eventfd.h>
#include <thread>
#include <time.h>
#include <unistd.h>

namespace
{
using namespace platform::threading;
using tests::TTestContext;

bool await(const std::atomic<bool>& ready)
{
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (!ready.load(std::memory_order_acquire))
    {
        if (std::chrono::steady_clock::now() >= end)
        {
            return false;
        }
        std::this_thread::yield();
    }
    return true;
}

struct SGate
{
    std::atomic<bool> entered{ false }, resume{ false };
    bool resumed{};

    void pause()
    {
        entered.store(true, std::memory_order_release);
        resumed = await(resume);
    }
};

//  Only the calling thread opts in. Each fault or gate is consumed once.
//  Linux links these wrappers into MorphicTests only, using the same Core
//  archive as Host and the modules.
struct SProbe
{
    static inline thread_local SProbe* active{};
    int descriptor{ -1 }, create_error{}, read_error{}, write_error{}, poll_error{}, clock_error{};
    unsigned creates{}, reads{}, writes{}, polls{};
    eventfd_t drained{};
    SGate* after_read{};
    SGate* before_write{};
    SGate* before_poll{};
    SGate* after_timeout{};
    short wake_fault{};
    short wake_events{}, source_events{};
    bool scripted_clock{};
    unsigned interruptions{};
    timespec now{}, timeouts[3]{};

    SProbe() { active = this; }
    ~SProbe() { active = nullptr; }
    SProbe(const SProbe&) = delete;
    SProbe& operator=(const SProbe&) = delete;
};

int fail_once(int& error)
{
    errno = error;
    error = 0;
    return -1;
}

void pause_once(SGate*& gate)
{
    if (!gate) return;
    const int saved = errno;
    gate->pause();
    gate = nullptr;
    errno = saved;
}
}

extern "C"
{
int __real_eventfd(const unsigned initial, const int flags);
int __real_eventfd_read(const int descriptor, eventfd_t* const value);
int __real_eventfd_write(const int descriptor, const eventfd_t value);
int __real_ppoll(pollfd* const descriptors, const nfds_t count, const timespec* const timeout,
    const sigset_t* const mask);
int __real_clock_gettime(const clockid_t clock, timespec* const now);

int __wrap_eventfd(const unsigned initial, const int flags)
{
    SProbe* const probe = SProbe::active;
    if (!probe) return __real_eventfd(initial, flags);
    ++probe->creates;
    if (probe->create_error)
    {
        return fail_once(probe->create_error);
    }
    probe->descriptor = __real_eventfd(initial, flags);
    return probe->descriptor;
}

int __wrap_eventfd_read(const int descriptor, eventfd_t* const value)
{
    SProbe* const probe = SProbe::active;
    if (!probe)
    {
        return __real_eventfd_read(descriptor, value);
    }
    ++probe->reads;
    if (probe->read_error)
    {
        return fail_once(probe->read_error);
    }
    const int result = __real_eventfd_read(descriptor, value);
    if (!result) probe->drained = *value;
    pause_once(probe->after_read);
    return result;
}

int __wrap_eventfd_write(const int descriptor, const eventfd_t value)
{
    SProbe* const probe = SProbe::active;
    if (probe)
    {
        ++probe->writes;
        if (probe->write_error)
        {
            return fail_once(probe->write_error);
        }
        pause_once(probe->before_write);
    }
    return __real_eventfd_write(descriptor, value);
}

int __wrap_clock_gettime(const clockid_t clock, timespec* const now)
{
    SProbe* const probe = SProbe::active;
    if (probe && (clock == CLOCK_MONOTONIC))
    {
        if (probe->clock_error)
        {
            return fail_once(probe->clock_error);
        }
        if (probe->scripted_clock)
        {
            *now = probe->now;
            return 0;
        }
    }
    return __real_clock_gettime(clock, now);
}

int __wrap_ppoll(pollfd* const descriptors, const nfds_t count, const timespec* const timeout,
    const sigset_t* const mask)
{
    SProbe* const probe = SProbe::active;
    if (!probe)
    {
        return __real_ppoll(descriptors, count, timeout, mask);
    }
    ++probe->polls;
    if (probe->poll_error)
    {
        return fail_once(probe->poll_error);
    }
    if (probe->wake_fault)
    {
        descriptors[0].revents = probe->wake_fault;
        probe->wake_fault = 0;
        return 1;
    }
    if (probe->scripted_clock && (probe->polls <= 3u))
    {
        probe->timeouts[probe->polls - 1u] = *timeout;
        if (probe->polls <= probe->interruptions)
        {
            ++probe->now.tv_sec;
            errno = EINTR;
            return -1;
        }
    }
    pause_once(probe->before_poll);
    const int result = __real_ppoll(descriptors, count, timeout, mask);
    if (result == 0)
    {
        if (probe->scripted_clock) ++probe->now.tv_sec;
        pause_once(probe->after_timeout);
    }
    if (result > 0)
    {
        probe->wake_events = descriptors[0].revents;
        probe->source_events = (count == 2u) ? descriptors[1].revents : 0;
    }
    return result;
}
}

namespace
{
CWaitDeadline deadline(TTestContext& ctx, const std::uint64_t milliseconds = 0u)
{
    CWaitDeadline limit;
    TEST_EXPECT(ctx, (limit.set_after_milliseconds(milliseconds).code == EWaitError::none));
    return limit;
}

void drain_and_acknowledge(TTestContext& ctx)
{
    SProbe probe;
    COwnerWait owner;
    TEST_EXPECT(ctx, (owner.initialise().code == EWaitError::none));
    const SWakeEndpoint wake = owner.endpoint();
    const CWaitDeadline immediate = deadline(ctx);
    for (unsigned i = 0u; i < 128u; ++i)
    {
        TEST_EXPECT(ctx, wake.signal());
    }
    TEST_EXPECT(ctx, (probe.writes == 1u));

    //  A second publisher after the read must coalesce into the acquired
    //  pass. Clearing pending before draining would leave a second write.
    SGate gate;
    probe.after_read = &gate;
    bool published = false;
    unsigned writes = 0u;
    std::atomic<unsigned> durable{ 0u };
    std::thread producer([&] {
        SProbe publisher;
        if (await(gate.entered))
        {
            durable.store(42u, std::memory_order_relaxed);
            published = wake.signal();
            writes = publisher.writes;
        }
        gate.resume.store(true, std::memory_order_release);
    });
    TEST_EXPECT(ctx, (owner.begin_cycle().code == EWaitError::none));
    TEST_EXPECT(ctx, (durable.load(std::memory_order_relaxed) == 42u));
    producer.join();
    TEST_EXPECT(ctx, gate.resumed);
    TEST_EXPECT(ctx, published);
    TEST_EXPECT(ctx, (writes == 0u));
    TEST_EXPECT(ctx, (probe.drained == 1u));
    TEST_EXPECT(ctx, (owner.wait(immediate).status == EOwnerWaitStatus::timed_out));

    //  The very next publication needs a fresh wake.
    TEST_EXPECT(ctx, wake.signal());
    TEST_EXPECT(ctx, (probe.writes == 2u));
    TEST_EXPECT(ctx, (owner.wait(immediate).status == EOwnerWaitStatus::activity));
    TEST_EXPECT(ctx, (owner.begin_cycle().code == EWaitError::none));
    TEST_EXPECT(ctx, (owner.wait(immediate).status == EOwnerWaitStatus::timed_out));
}

void delayed_write(TTestContext& ctx, const bool release)
{
    SProbe probe;
    {
        COwnerWait owner;
        TEST_EXPECT(ctx, (owner.initialise().code == EWaitError::none));
        const SWakeEndpoint wake = owner.endpoint();
        const CWaitDeadline immediate = deadline(ctx);
        SGate gate;
        std::atomic<bool> terminal{ false };
        bool notified = false;
        std::thread producer([&] {
            SProbe publisher;
            publisher.before_write = &gate;
            terminal.store(true, std::memory_order_release);
            notified = wake.signal();
        });
        TEST_EXPECT(ctx, await(gate.entered));
        TEST_EXPECT(ctx, terminal.load(std::memory_order_acquire));
        TEST_EXPECT(ctx, (owner.wait(immediate).status == EOwnerWaitStatus::activity));
        TEST_EXPECT(ctx, (owner.begin_cycle().code == EWaitError::none));
        TEST_EXPECT(ctx, (owner.wait(immediate).status == EOwnerWaitStatus::timed_out));
        if (release)
        {
            owner.release();
            TEST_EXPECT(ctx, (owner.wait(immediate).status == EOwnerWaitStatus::released));
            TEST_EXPECT(ctx, (owner.begin_cycle().code == EWaitError::none));
        }
        TEST_EXPECT(ctx, (fcntl(probe.descriptor, F_GETFD) >= 0));
        gate.resume.store(true, std::memory_order_release);
        producer.join();
        TEST_EXPECT(ctx, gate.resumed);
        TEST_EXPECT(ctx, notified);
        const EOwnerWaitStatus hint = release ? EOwnerWaitStatus::released : EOwnerWaitStatus::activity;
        TEST_EXPECT(ctx, (owner.wait(immediate).status == hint));
        TEST_EXPECT(ctx, (owner.begin_cycle().code == EWaitError::none));
        TEST_EXPECT(ctx, (probe.drained == 1u));
        const EOwnerWaitStatus idle = release ? EOwnerWaitStatus::released : EOwnerWaitStatus::timed_out;
        TEST_EXPECT(ctx, (owner.wait(immediate).status == idle));
        TEST_EXPECT(ctx, (probe.creates == 1u));
    }
    TEST_EXPECT(ctx, ((fcntl(probe.descriptor, F_GETFD) == -1) && (errno == EBADF)));
}

void park_boundary(TTestContext& ctx, const bool release, const bool at_timeout)
{
    COwnerWait owner;
    SProbe probe;
    TEST_EXPECT(ctx, (owner.initialise().code == EWaitError::none));
    TEST_EXPECT(ctx, (owner.begin_cycle().code == EWaitError::none));
    SGate gate;
    if (at_timeout) probe.after_timeout = &gate;
    else probe.before_poll = &gate;
    bool notified = false;
    std::thread producer([&] {
        if (await(gate.entered))
        {
            if (release)
            {
                owner.release();
                notified = true;
            }
            else
            {
                notified = owner.endpoint().signal();
            }
        }
        gate.resume.store(true, std::memory_order_release);
    });
    probe.scripted_clock = true;
    const SOwnerWaitResult result = owner.wait(deadline(ctx, (at_timeout ? 0u : 5000u)));
    probe.scripted_clock = false;
    producer.join();
    TEST_EXPECT(ctx, (probe.timeouts[0].tv_sec == (at_timeout ? 0 : 5)));
    TEST_EXPECT(ctx, (probe.timeouts[0].tv_nsec == 0));
    TEST_EXPECT(ctx, gate.resumed);
    TEST_EXPECT(ctx, notified);
    TEST_EXPECT(ctx, (result.status == (release ? EOwnerWaitStatus::released : EOwnerWaitStatus::activity)));
    TEST_EXPECT(ctx, (probe.polls == 1u));
    if (!at_timeout) TEST_EXPECT(ctx, (probe.wake_events == POLLIN));
}

void expect_fault(TTestContext& ctx, const SOwnerWaitResult result, const EOwnerWaitStatus status,
    const EOwnerWaitDomain domain, const EOwnerWaitOperation operation, const std::uint32_t error)
{
    TEST_EXPECT(ctx, (result.status == status));
    TEST_EXPECT(ctx, (result.diagnostic.domain == domain));
    TEST_EXPECT(ctx, (result.diagnostic.operation == operation));
    TEST_EXPECT(ctx, (result.diagnostic.native_error == error));
}

void borrowed_descriptors(TTestContext& ctx)
{
    //  This case owns its subprocess. Make descriptor zero the read end.
    (void)close(STDIN_FILENO);
    int pipe[2]{ -1, -1 };
    TEST_EXPECT(ctx, (pipe2(pipe, (O_NONBLOCK | O_CLOEXEC)) == 0));
    if (pipe[0] < 0) return;
    TEST_EXPECT(ctx, (pipe[0] == 0));
    const SOwnerWaitSource source{ EOwnerWaitSourceKind::readable_descriptor, pipe[0], UINT64_MAX };
    const CWaitDeadline immediate = deadline(ctx);
    SProbe probe;
    {
        COwnerWait owner;
        TEST_EXPECT(ctx, (owner.initialise().code == EWaitError::none));
        TEST_EXPECT(ctx, (owner.wait(immediate, source).status == EOwnerWaitStatus::timed_out));
        const SOwnerWaitSource alias{ EOwnerWaitSourceKind::readable_descriptor, probe.descriptor, 1u };
        TEST_EXPECT(ctx, (owner.wait(immediate, alias).status == EOwnerWaitStatus::invalid_argument));

        //  Both descriptors are ready. Neither wait nor acknowledgement
        //  consumes any data from the loan, even on an expired deadline.
        TEST_EXPECT(ctx, (write(pipe[1], "A", 1u) == 1));
        TEST_EXPECT(ctx, owner.endpoint().signal());
        TEST_EXPECT(ctx, (owner.wait(immediate, source).status == EOwnerWaitStatus::native_activity));
        TEST_EXPECT(ctx, (probe.wake_events == POLLIN));
        TEST_EXPECT(ctx, (probe.source_events == POLLIN));
        TEST_EXPECT(ctx, (owner.wait(immediate).status == EOwnerWaitStatus::activity));
        TEST_EXPECT(ctx, (owner.begin_cycle().code == EWaitError::none));
        TEST_EXPECT(ctx, (owner.wait(immediate, source).status == EOwnerWaitStatus::native_activity));
        char value{};
        TEST_EXPECT(ctx, ((read(pipe[0], &value, 1u) == 1) && (value == 'A')));
        TEST_EXPECT(ctx, (owner.wait(immediate, source).status == EOwnerWaitStatus::timed_out));

        //  The source becomes readable after a timed ppoll returns zero.
        //  The final readiness check has to see it even without engine work.
        SGate gate;
        probe.after_timeout = &gate;
        bool sent = false;
        std::thread producer([&] {
            if (await(gate.entered)) sent = write(pipe[1], "B", 1u) == 1;
            gate.resume.store(true, std::memory_order_release);
        });
        //  Hold awake time fixed until the real timed poll returns. A
        //  descheduled owner must still perform a positive park first.
        probe.polls = 0u;
        probe.scripted_clock = true;
        const SOwnerWaitResult late = owner.wait(deadline(ctx, 20u), source);
        probe.scripted_clock = false;
        producer.join();
        TEST_EXPECT(ctx, (probe.polls == 2u));
        TEST_EXPECT(ctx, ((probe.timeouts[0].tv_sec == 0) && (probe.timeouts[0].tv_nsec == 20000000L)));
        TEST_EXPECT(ctx, ((probe.timeouts[1].tv_sec == 0) && (probe.timeouts[1].tv_nsec == 0L)));
        TEST_EXPECT(ctx, gate.resumed);
        TEST_EXPECT(ctx, sent);
        TEST_EXPECT(ctx, (late.status == EOwnerWaitStatus::native_activity));

        TEST_EXPECT(ctx, (close(pipe[1]) == 0));
        TEST_EXPECT(ctx, owner.endpoint().signal());
        expect_fault(ctx, owner.wait(immediate, source), EOwnerWaitStatus::source_failure,
            EOwnerWaitDomain::poll_events, EOwnerWaitOperation::poll_source, (POLLIN | POLLHUP));
        TEST_EXPECT(ctx, (owner.error().code == EWaitError::none));
        TEST_EXPECT(ctx, (owner.wait(immediate).status == EOwnerWaitStatus::activity));
        TEST_EXPECT(ctx, (owner.begin_cycle().code == EWaitError::none));
        TEST_EXPECT(ctx, (owner.wait(immediate).status == EOwnerWaitStatus::timed_out));
    }
    char value{};
    TEST_EXPECT(ctx, ((read(pipe[0], &value, 1u) == 1) && (value == 'B')));
    TEST_EXPECT(ctx, (close(pipe[0]) == 0));

    //  Reuse zero for the aggregate itself. Exercise real POLLERR and
    //  POLLNVAL without closing a descriptor during a borrow.
    {
        COwnerWait owner;
        TEST_EXPECT(ctx, (owner.initialise().code == EWaitError::none));
        TEST_EXPECT(ctx, (probe.descriptor == 0));
        TEST_EXPECT(ctx, (fcntl(0, F_GETFD) == FD_CLOEXEC));
        const int flags = fcntl(0, F_GETFL);
        TEST_EXPECT(ctx, ((flags >= 0) && (flags & O_NONBLOCK)));
        TEST_EXPECT(ctx, (pipe2(pipe, (O_NONBLOCK | O_CLOEXEC)) == 0));
        TEST_EXPECT(ctx, (close(pipe[0]) == 0));
        const SOwnerWaitSource broken{ EOwnerWaitSourceKind::readable_descriptor, pipe[1], 2u };
        expect_fault(ctx, owner.wait(immediate, broken), EOwnerWaitStatus::source_failure,
            EOwnerWaitDomain::poll_events, EOwnerWaitOperation::poll_source, POLLERR);
        TEST_EXPECT(ctx, (close(pipe[1]) == 0));
        expect_fault(ctx, owner.wait(immediate, broken), EOwnerWaitStatus::source_failure,
            EOwnerWaitDomain::poll_events, EOwnerWaitOperation::poll_source, POLLNVAL);
        TEST_EXPECT(ctx, owner.endpoint().signal());
        TEST_EXPECT(ctx, (owner.wait(immediate).status == EOwnerWaitStatus::activity));
        TEST_EXPECT(ctx, (owner.begin_cycle().code == EWaitError::none));
        TEST_EXPECT(ctx, (owner.wait(immediate).status == EOwnerWaitStatus::timed_out));
    }
    TEST_EXPECT(ctx, ((fcntl(0, F_GETFD) == -1) && (errno == EBADF)));
}

void interruption_and_expiry(TTestContext& ctx)
{
    COwnerWait owner;
    SProbe probe;
    probe.create_error = EINTR;
    TEST_EXPECT(ctx, (owner.initialise().code == EWaitError::none));
    TEST_EXPECT(ctx, (probe.creates == 2u));
    probe.write_error = EINTR;
    TEST_EXPECT(ctx, owner.endpoint().signal());
    TEST_EXPECT(ctx, (probe.writes == 2u));
    probe.read_error = EINTR;
    TEST_EXPECT(ctx, (owner.begin_cycle().code == EWaitError::none));
    TEST_EXPECT(ctx, (probe.reads == 2u));
    TEST_EXPECT(ctx, (probe.drained == 1u));

    //  Advance the clock one second on each of two injected EINTR returns.
    //  The final zero-duration poll uses the real descriptors.
    probe.scripted_clock = true;
    probe.interruptions = 2u;
    probe.now.tv_sec = 100;
    const SOwnerWaitResult expired = owner.wait(deadline(ctx, 1750u));
    probe.scripted_clock = false;
    TEST_EXPECT(ctx, (expired.status == EOwnerWaitStatus::timed_out));
    TEST_EXPECT(ctx, (probe.polls == 3u));
    TEST_EXPECT(ctx, ((probe.timeouts[0].tv_sec == 1) && (probe.timeouts[0].tv_nsec == 750000000L)));
    TEST_EXPECT(ctx, ((probe.timeouts[1].tv_sec == 0) && (probe.timeouts[1].tv_nsec == 750000000L)));
    TEST_EXPECT(ctx, ((probe.timeouts[2].tv_sec == 0) && (probe.timeouts[2].tv_nsec == 0L)));
    const CWaitDeadline real = deadline(ctx, 1u);
    TEST_EXPECT(ctx, (owner.wait(real).status == EOwnerWaitStatus::timed_out));
    std::uint64_t remaining = 0u;
    TEST_EXPECT(ctx, (real.remaining_nanoseconds(remaining).code == EWaitError::none));
    TEST_EXPECT(ctx, (remaining == 0u));

    //  A real saturated nonblocking eventfd already has a wake outstanding.
    TEST_EXPECT(ctx, (__real_eventfd_write(probe.descriptor, (UINT64_MAX - 1u)) == 0));
    TEST_EXPECT(ctx, owner.endpoint().signal());
    TEST_EXPECT(ctx, (owner.begin_cycle().code == EWaitError::none));
    TEST_EXPECT(ctx, (probe.drained == (UINT64_MAX - 1u)));
    TEST_EXPECT(ctx, (owner.wait(deadline(ctx)).status == EOwnerWaitStatus::timed_out));
    TEST_EXPECT(ctx, (owner.error().code == EWaitError::none));
}

void failures(TTestContext& ctx)
{
    const CWaitDeadline immediate = deadline(ctx);
    {
        //  Fail the worker write only. The independent Host eventfd must
        //  remain readable and the ordinary epoch must still advance.
        COwnerWait host;
        TEST_EXPECT(ctx, (host.initialise().code == EWaitError::none));
        threading::CThreadResources worker{ module_ids::executable, module_ids::executive, thread_ids::executive, {} };
        SProbe probe;
        TEST_EXPECT(ctx, (worker.idle_wake.initialise().code == EWaitError::none));
        TEST_EXPECT(ctx, worker.wait_predicate.acquire_control());
        worker.native_wait = &worker.idle_wake;
        worker.wait_target = &worker.wait_predicate;
        worker.owner_wake = host.endpoint();
        threading::CNotification notification;
        TEST_EXPECT(ctx, worker.pin_notification(notification));
        probe.write_error = EIO;
        TEST_EXPECT(ctx, !notification.endpoint().signal());
        TEST_EXPECT(ctx, (worker.idle_wake.diagnostic().native_error == EIO));
        TEST_EXPECT(ctx, (host.wait(immediate).status == EOwnerWaitStatus::activity));
        TEST_EXPECT(ctx, (notification.reader().pending() && !notification.reader().failed()));
        notification.reader().clear_pending();
        TEST_EXPECT(ctx, notification.endpoint().signal());
        TEST_EXPECT(ctx, ((worker.wait_predicate.get_word() == 2u) && (probe.writes == 2u)));
        worker.unpin_notification();
        worker.wait_predicate.release_control();
    }
    {
        COwnerWait owner;
        SProbe probe;
        probe.create_error = EMFILE;
        const WaitError failure = owner.initialise();
        TEST_EXPECT(ctx, (failure.code == EWaitError::native_failure));
        TEST_EXPECT(ctx, (failure.native_error == EMFILE));
        TEST_EXPECT(ctx, !owner.endpoint().is_valid());
        TEST_EXPECT(ctx, (owner.initialise().code == EWaitError::none));
        probe.clock_error = EIO;
        expect_fault(ctx, owner.wait(immediate), EOwnerWaitStatus::native_failure,
            EOwnerWaitDomain::errno_value, EOwnerWaitOperation::clock, EIO);
        TEST_EXPECT(ctx, (probe.polls == 0u));
    }
    {
        COwnerWait owner;
        SProbe probe;
        TEST_EXPECT(ctx, (owner.initialise().code == EWaitError::none));
        //  The notification was accepted before its wake failed. Both
        //  pending and failure must survive without replaying publication.
        std::atomic<std::uint32_t> pending{ 0u };
        threading::CNotification notification;
        TEST_EXPECT(ctx, notification.initialise(pending, owner.endpoint()));
        probe.write_error = EIO;
        TEST_EXPECT(ctx, !notification.endpoint().signal());
        TEST_EXPECT(ctx, notification.reader().pending());
        TEST_EXPECT(ctx, notification.reader().failed());
        TEST_EXPECT(ctx, (pending.load(std::memory_order_acquire) == 1u));
        TEST_EXPECT(ctx, !owner.endpoint().signal());
        TEST_EXPECT(ctx, (probe.writes == 1u));
        TEST_EXPECT(ctx, (owner.error().code == EWaitError::native_failure));
        TEST_EXPECT(ctx, (owner.begin_cycle().native_error == EIO));
        probe.write_error = EBADF;
        owner.release();
        TEST_EXPECT(ctx, (probe.writes == 2u));
        expect_fault(ctx, owner.wait(immediate), EOwnerWaitStatus::native_failure,
            EOwnerWaitDomain::errno_value, EOwnerWaitOperation::signal, EIO);
    }
    {
        COwnerWait owner;
        SProbe probe;
        TEST_EXPECT(ctx, (owner.initialise().code == EWaitError::none));
        TEST_EXPECT(ctx, owner.endpoint().signal());
        probe.read_error = EBADF;
        TEST_EXPECT(ctx, (owner.begin_cycle().native_error == EBADF));
        expect_fault(ctx, owner.wait(immediate), EOwnerWaitStatus::native_failure,
            EOwnerWaitDomain::errno_value, EOwnerWaitOperation::reset, EBADF);
    }
    {
        COwnerWait owner;
        SProbe probe;
        TEST_EXPECT(ctx, (owner.initialise().code == EWaitError::none));
        probe.poll_error = ENOMEM;
        expect_fault(ctx, owner.wait(immediate), EOwnerWaitStatus::native_failure,
            EOwnerWaitDomain::errno_value, EOwnerWaitOperation::wait, ENOMEM);
        TEST_EXPECT(ctx, (owner.begin_cycle().native_error == ENOMEM));
    }
    for (const short fault : { POLLHUP, POLLERR, POLLNVAL })
    {
        COwnerWait owner;
        SProbe probe;
        TEST_EXPECT(ctx, (owner.initialise().code == EWaitError::none));
        probe.wake_fault = fault;
        expect_fault(ctx, owner.wait(immediate), EOwnerWaitStatus::native_failure,
            EOwnerWaitDomain::poll_events, EOwnerWaitOperation::poll_wake, static_cast<std::uint32_t>(fault));
        TEST_EXPECT(ctx, !owner.endpoint().signal());
    }
}
}

int poll_test_wakes(const int engine, const int device, const int timeout, bool& engine_ready, bool& device_ready) noexcept
{
    pollfd descriptors[]{ { engine, POLLIN, 0 }, { device, POLLIN, 0 } };
    const int result = poll(descriptors, 2u, timeout);
    device_ready = (descriptors[1].revents & POLLIN) != 0;
    engine_ready = (descriptors[0].revents & POLLIN) != 0;
    return result;
}

bool run_owner_wait_linux_tests(TTestContext& ctx, const char* const case_name)
{
    if (std::strcmp(case_name, "linux-boundaries") == 0)
    {
        drain_and_acknowledge(ctx);
        delayed_write(ctx, false);
        delayed_write(ctx, true);
        for (const bool release : { false, true })
        {
            park_boundary(ctx, release, false);
            park_boundary(ctx, release, true);
        }
    }
    else if (std::strcmp(case_name, "linux-descriptors") == 0)
    {
        borrowed_descriptors(ctx);
    }
    else if (std::strcmp(case_name, "linux-deadline") == 0)
    {
        interruption_and_expiry(ctx);
    }
    else if (std::strcmp(case_name, "linux-failures") == 0)
    {
        failures(ctx);
    }
    else
    {
        return false;
    }
    return true;
}
#endif
