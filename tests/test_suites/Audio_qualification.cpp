
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    Audio_qualification.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    30 Dec 26
//
//  Opt-in observations on the Audio owner. No wall-clock assertions in CI.

#include "tests/test_suites/Audio_test_suite.hpp"
#include "audio/runtime/audio_execution.hpp"
#include "framework/module/TExecutionInstance.hpp"
#include "framework/system/system_ids.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include "platform/threading/awake_clock.hpp"
#include "tests/support/test_allocator.hpp"
#include "tests/support/test_scopes.hpp"
#if MV_PLATFORM_WINDOWS
#include "tests/test_suites/Wasapi_test_device.hpp"
#else
#include "audio/runtime/alsa_output.hpp"
#include "audio/runtime/pulse_output.hpp"
#include <string>
#include <time.h>
#endif
#include <algorithm>
#include "executive/runtime/audio_generator.hpp"
#include <vector>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <type_traits>

namespace audio
{
struct SAudioQualification
{
    static CAudioRun& run(CAudioExecution& execution) { return execution.m_run; }
};
}

namespace
{
using namespace platform::threading;
using audio::CAudioRun;
using audio::SPcmProgress;
using modules::EExecutionEvent;
using modules::ETestRunStatus;
using Time = std::uint64_t;

constexpr Time ms = 1000000u;
constexpr Time second = 1000u * ms;
constexpr Time interval = 250u * ms;
constexpr Time cheap = 10u * second;
constexpr Time pause = 56u * second;
constexpr Time minute = 60u * second;

//  Allocate and populate the whole observation schedule before opening.
//  A long run keeps one stream, with repeated phases and changing cadence.
struct SPlan
{
    const Time duration;
    std::vector<Time> due;
    unsigned changes{};

    explicit SPlan(const unsigned minutes) : duration{ minutes * minute }
    {
        constexpr unsigned irregular[]{ 137u, 83u, 191u, 89u };
        for (unsigned i = 0; i < minutes; ++i)
        {
            unsigned step{};
            for (Time t = cheap; t < minute; )
            {
                if ((t < pause) || (t >= (pause + second))) due.push_back((i * minute) + t);
                const unsigned cadence = i % 3u;
                t += (cadence == 0u) ? interval : ((cadence == 1u) ? 100u : irregular[step++ & 3u]) * ms;
            }
        }
        changes = static_cast<unsigned>(due.size());
        due.push_back(duration);
    }
};

Time now()
{
    Time value{};
    if (query_awake_nanoseconds(value).code != EWaitError::none)
    {
        std::abort();
    }
    return value;
}

Time owner_cpu()
{
#if MV_PLATFORM_WINDOWS
    FILETIME creation{}, exit_time{}, kernel{}, user{};
    if (!GetThreadTimes(GetCurrentThread(), &creation, &exit_time, &kernel, &user))
    {
        std::abort();
    }
    const auto ticks = [](const FILETIME t) { return (Time{ t.dwHighDateTime } << 32u) | t.dwLowDateTime; };
    return (ticks(kernel) + ticks(user)) * 100u;
#else
    timespec value{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &value))
    {
        std::abort();
    }
    return (static_cast<Time>(value.tv_sec) * second) + static_cast<Time>(value.tv_nsec);
#endif
}

double milliseconds(const Time ns) { return static_cast<double>(ns) / ms; }

//  A producer publishes only an index. The owner reads the latest after
//  acknowledging its wake. All scheduled times stay relative to start.
struct SProducer
{
    const SPlan& plan;
    std::atomic<unsigned> published{};
    std::atomic<bool> quit{};
    bool failed{};
    Time publication_lag{}, stop_sent{}, load_cpu{};

    void publish(const SWakeEndpoint wake, const Time start)
    {
        unsigned index{};
        Time load_start{};
        while (!quit.load())
        {
            const Time time = now();
            const Time elapsed = time - start;
            const Time offset = elapsed % minute;
            const bool load = (offset >= (40u * second)) && (offset < (55u * second));
            if (load && !load_start) load_start = owner_cpu();
            if (!load && load_start)
            {
                load_cpu += owner_cpu() - load_start;
                load_start = 0u;
            }
            const Time due = plan.due[index];
            if (elapsed >= due)
            {
                if (index == plan.changes) stop_sent = time;
                else publication_lag = std::max(publication_lag, (elapsed - due));
                published.store(++index);
                if (!wake.signal()) failed = true;
                if (failed || (index > plan.changes)) return;
            }
            else if (!load)
            {
                std::this_thread::sleep_for(std::chrono::nanoseconds(std::min((due - elapsed), (10u * ms))));
            }
        }
    }
};

struct SPhase
{
    const char* name;
    Time end;
    Time cpu{}, wall{}, gap{}, service{}, writes_gap{}, lead{ UINT64_MAX }, events{}, frames{}, turns{}, waits{};
    unsigned demand{};
};

//  At most one committed suffix and one change waiting for generation.
//  Only a write crossing the recorded position delivers a change.
struct SResponses
{
    struct SMark { Time frame{}, due{}; unsigned index{}, harmonics{}; };

    const SPlan& plan;
    std::vector<Time> samples;
    std::vector<SMark> accepted;
    explicit SResponses(const SPlan& schedule)
        : plan{ schedule }, samples(schedule.changes), accepted(schedule.changes) {}
    SMark pending[2]{};
    unsigned seen{}, count{}, delivered{}, crossed_interval{}, superseded{};
    Time worst_lag{};

    unsigned update(const Time committed, const Time start, const unsigned index, const Time time)
    {
        superseded += index - seen - 1u;
        seen = index;
        const Time due = start + plan.due[index - 1u];
        worst_lag = std::max(worst_lag, (time - due));
        if (count && (pending[count - 1u].frame == committed))
        {
            --count;
            ++superseded;
        }
        constexpr unsigned harmonics[]{ 4u, 16u, 0u };
        const unsigned next = (delivered + count) % 3u;
        pending[count++] = { committed, due, index, harmonics[next] };
        return pending[count - 1u].harmonics;
    }

    void accept(const Time position, const Time time)
    {
        if (!count || (position <= pending[0].frame)) return;
        const Time delay = time - pending[0].due;
        accepted[delivered] = pending[0];
        samples[delivered++] = delay;
        const unsigned index = pending[0].index;
        if (delay >= (plan.due[index] - plan.due[index - 1u])) ++crossed_interval;
        pending[0] = pending[1];
        --count;
    }

    void report()
    {
        for (unsigned i = 0; i < delivered; ++i)
        {
            const SMark& mark = accepted[i];
            std::printf("update=%u scheduled_ms=%.0f harmonics=%u frame=%llu submit_ms=%.3f\n",
                mark.index, milliseconds(plan.due[mark.index - 1u]), mark.harmonics,
                static_cast<unsigned long long>(mark.frame), milliseconds(samples[i]));
        }
        std::sort(samples.begin(), (samples.begin() + delivered));
        const auto percentile = [&](const unsigned percent)
        {
            const unsigned rank = ((percent * delivered) + 99u) / 100u;
            return rank ? milliseconds(samples[rank - 1u]) : 0.0;
        };
        std::printf("scheduled=%u accepted=%u superseded=%u unseen=%u pending=%u apply_max_ms=%.3f "
            "submit_p50_ms=%.3f submit_p95_ms=%.3f submit_max_ms=%.3f at_least_one_interval=%u\n",
            plan.changes, delivered, superseded, (plan.changes - seen), count, milliseconds(worst_lag),
            percentile(50u), percentile(95u), percentile(100u), crossed_interval);
    }
};

#if MV_PLATFORM_WINDOWS
Time events(const audio::CWasapiOutput& output) { return output.depletions(); }
#else
Time events(const audio::CPulseOutput& output) { return pulse_underflows(output); }
Time events(const audio::CAlsaOutput&) { return alsa_preparations(); }
#endif

//  Observe the exact write boundary, before another service pass or wait.
//  Supervised endpoints receive zeros even during priming and retries.
template<class Output>
struct TObserve final : audio::IAudioOutput
{
    Output& output;
    const bool silent;
    SResponses responses;
    SPhase* phase{};
    Time start_time{}, accepted{}, prime{}, first_progress{}, last_write{}, event_count{}, close_time{};
    unsigned rate{}, initial{}, target{}, period{};
    static constexpr float silence[CAudioRun::k_block << 1u]{};

    TObserve(Output& device, const bool mute, const SPlan& plan)
        : output{ device }, silent{ mute }, responses{ plan } {}

    ETestRunStatus open(std::uint32_t& frequency) noexcept override
    {
        const ETestRunStatus status = output.open(frequency);
        if (status == ETestRunStatus::success)
        {
            rate = frequency;
            initial = progress().writable;
            target = initial;
#if MV_PLATFORM_LINUX
            if constexpr (std::is_same_v<Output, audio::CPulseOutput>)
            {
                pulse_buffer(output, target, period);
            }
            else period = alsa_period();
#endif
            event_count = events(output);
        }
        return status;
    }
    SPcmProgress progress() const noexcept override { return output.progress(); }
    bool start(const Time end) noexcept override
    {
        prime = accepted;
        if (!output.start(end)) return false;
        start_time = now();
        return true;
    }
    bool refresh() noexcept override
    {
        if (!output.refresh()) return false;
        const SPcmProgress demand = progress();
        if (!first_progress && demand.consumed)
        {
            first_progress = now() - start_time;
        }
        if (phase)
        {
            phase->lead = std::min(phase->lead, (accepted - demand.consumed));
            phase->demand = std::max(phase->demand, demand.writable);
        }
        return true;
    }
    std::int32_t write(const float* const samples, const std::uint32_t frames) noexcept override
    {
        const std::int32_t count = output.write((silent ? silence : samples), frames);
        if (count > 0)
        {
            const Time time = now();
            accepted += static_cast<unsigned>(count);
            if (phase)
            {
                phase->frames += static_cast<unsigned>(count);
                phase->writes_gap = std::max(phase->writes_gap, (time - last_write));
                responses.accept(accepted, time);
            }
            last_write = time;
        }
        return count;
    }
    void observe_events()
    {
        if (!phase) return;
        const Time total = events(output);
        phase->events += total - event_count;
        event_count = total;
    }
    bool close() noexcept override
    {
        observe_events();
        const Time before = now();
        const bool ok = output.close();
        close_time = now() - before;
        return ok;
    }
};

//  Bounded direct requests exercise Audio's busy replies without measuring
//  logging, a growing reply queue or the rest of the Host.
struct STransport
{
    Time replies{};
    std::int32_t retiring{ -1 };
    unsigned retired{};
    bool quiescent{};

    static modules::ESubmission MV_STD_ABI_CALL reply(void* const context, const modules::SDestination&,
        const threading::CErasedPodMsg& message) noexcept
    {
        modules::RunTestsResult result;
        STransport& self = *static_cast<STransport*>(context);
        if (!message.copy_payload_to(result) || (result.module != module_ids::audio))
        {
            return modules::ESubmission::invalid;
        }
        if (result.status == ETestRunStatus::busy) ++self.replies;
        else if ((result.status == ETestRunStatus::cancelled) && (self.retiring >= 0) &&
            (message.query_async_slot() == self.retiring))
        {
            self.retiring = -1;
            ++self.retired;
        }
        else return modules::ESubmission::invalid;
        return modules::ESubmission::accepted;
    }
    static modules::ESubmission MV_STD_ABI_CALL control(void* const context, const modules::SExecutionIntent& intent) noexcept
    {
        if (intent.kind == modules::SExecutionIntent::EKind::connection_quiescent)
        {
            static_cast<STransport*>(context)->quiescent = true;
        }
        return modules::ESubmission::accepted;
    }
    static modules::SConnectionQuery MV_STD_ABI_CALL query(void* const, const modules::SDestination& destination) noexcept
    {
        return { destination.token, system_ids::executive, 1u, 0u };
    }
};

struct SService
{
    audio::CAudioExecution& execution;
    modules::SExecutionProgress progress{};
    std::int32_t slot{}, current{};

    bool send(const modules::SAudioGenerator& generator)
    {
        if (slot == INT32_MAX) return false;
        const bool update = generator.operation == modules::EAudioOperation::update;
        const std::int32_t id = update ? current : ++slot;
        const threading::CErasedPodMsg message = threading::make_pod_message(id, generator);
        if (!current || (generator.operation == modules::EAudioOperation::replace)) current = id;
        return invoke(EExecutionEvent::message, &message);
    }

    bool invoke(const EExecutionEvent event, const threading::CErasedPodMsg* const message = nullptr)
    {
        modules::SInvocation call;
        call.event = event;
        call.source.kind = connections::SSource::EKind::direct;
        call.source.address = system_ids::executive;
        call.source.connection.value = 31u;
        call.notification.connection.value = 31u;
        call.message = message;
        return execution.handle(call, progress) == modules::EExecutionStatus::success;
    }
};

struct SPacing
{
#if MV_PLATFORM_WINDOWS
    tests::SWasapiDevice* script{};
    Time tick{};
#endif

    void advance(const Time elapsed)
    {
#if MV_PLATFORM_WINDOWS
        if (!script) return;
        const Time periods = elapsed / (10u * ms);
        const Time frames = (periods - tick) * 480u;
        script->padding -= static_cast<UINT32>(std::min<Time>(script->padding, frames));
        tick = periods;
#else
        (void)elapsed;
#endif
    }

    template<class Output>
    bool idle(COwnerWait& owner, TObserve<Output>& monitor, const Time delay)
    {
        if (!delay) return true;
        const Time time = now();
        Time latest = time + std::min(delay, (250u * ms));
#if MV_PLATFORM_WINDOWS
        if (script && monitor.start_time)
        {
            latest = std::min(latest, (monitor.start_time + ((tick + 1u) * 10u * ms)));
        }
#endif
        SOwnerWaitDiagnostic diagnostic{};
        const modules::EIdleResult result = monitor.output.wait(latest, diagnostic);
        if (result == modules::EIdleResult::resume) return true;
        if (result != modules::EIdleResult::engine_only)
        {
            return false;
        }
        const Time current = now();
        if (current >= latest) return true;
        CWaitDeadline deadline;
        if (deadline.set_after_nanoseconds(latest - current).code != EWaitError::none)
        {
            return false;
        }
        const EOwnerWaitStatus status = owner.wait(deadline).status;
        return (status == EOwnerWaitStatus::activity) || (status == EOwnerWaitStatus::timed_out);
    }
};

template<class Output>
bool measure(COwnerWait& owner, Output& output, SPacing pacing, const bool silent,
    memory::CMemoryContext& memory, const tests::TAllocationFailureFixture& fixture, const unsigned minutes)
{
    STransport transport;
    const modules::SCommunicationV1 functions{ &STransport::reply, nullptr, &STransport::control, &STransport::query };
    const modules::CCommunication communication{ functions, &transport };
    modules::SExecutionContext context;
    context.communication = &communication;
    const SPlan plan{ minutes };
    TObserve<Output> monitor{ output, silent, plan };
    executive::CAudioGenerator generators[2], rejected;
    constexpr executive::EToneDuration continuous = executive::EToneDuration::continuous;
    std::vector<SPhase> phases;
    for (unsigned i = 0; i < minutes; ++i)
    {
        const Time base = i * minute;
        phases.push_back({ i ? "held" : "cheap", base + cheap });
        phases.push_back({ "idle", base + (25u * second) });
        phases.push_back({ "busy", base + (40u * second) });
        phases.push_back({ "load", base + (55u * second) });
        phases.push_back({ "before_pause", base + pause });
        phases.push_back({ "paused", base + pause + second });
        phases.push_back({ "resumed", base + minute });
    }
    const Time before = now();
    using Instance = modules::TExecutionInstance<audio::CAudioExecution>;
    void* const handle = Instance::create_in(memory, context, monitor);
    if (!handle) return false;
    SService service{ *Instance::get(handle) };
    CAudioRun& run = audio::SAudioQualification::run(service.execution);
    bool ok = service.invoke(EExecutionEvent::start) && service.send(generators[0].request(continuous));
    while (ok && run.active() && !monitor.start_time)
    {
        ok = pacing.idle(owner, monitor, service.progress.next_wake_ns) &&
            (owner.begin_cycle().code == EWaitError::none) && service.invoke(EExecutionEvent::service_async);
    }
    if (!ok || !run.active())
    {
        std::printf("Audio preparation failed (status %u)\n", static_cast<unsigned>(run.result()));
        Instance::destroy(handle);
        return false;
    }

    const Time start = monitor.start_time;
    const Time live = memory.get_live_allocated_bytes();
    const std::size_t allocations = fixture.attempts;
    SProducer producer{ plan };
    Time busy_turns{};
    std::thread thread{ &SProducer::publish, &producer, owner.endpoint(), start };
    Time last = start, phase_start = start, cpu = owner_cpu();
    SPhase* phase = phases.data();
    bool stopped{};
    while (ok && run.active())
    {
        if (owner.begin_cycle().code != EWaitError::none)
        {
            ok = false;
            break;
        }
        const Time time = now();
        const Time elapsed = time - start;
        const unsigned index = producer.published.load();
        if (index > plan.changes)
        {
            stopped = true;
            break;
        }
        if (elapsed > (plan.duration + second)) break;
        while ((elapsed >= phase->end) && (phase->end < plan.duration))
        {
            const Time current = owner_cpu();
            phase->cpu = current - cpu;
            cpu = current;
            phase->wall = time - phase_start;
            phase_start = time;
            ++phase;
        }
        monitor.phase = phase;
        ++phase->turns;
        phase->gap = std::max(phase->gap, (time - last));
        last = time;
        pacing.advance(elapsed);
        if (index != monitor.responses.seen)
        {
            modules::SAudioGenerator change;
            change.operation = modules::EAudioOperation::update;
            const unsigned cycle = static_cast<unsigned>(elapsed / minute);
            if ((cycle < minutes) && (transport.retired == cycle) && ((elapsed % minute) >= (40u * second)))
            {
                transport.retiring = service.current;
                change = generators[(cycle + 1u) & 1u].request(continuous);
                change.operation = modules::EAudioOperation::replace;
                change.previous = service.current;
            }
            change.parameter = monitor.responses.update(run.committed(), start, index, now());
            ok = service.send(change);
        }
        const bool busy = ((phase - phases.data()) % 7) == 2;
        if (busy)
        {
            ++busy_turns;
            ok = ok && service.send(rejected.request(continuous));
        }
        ok = ok && service.invoke(EExecutionEvent::service_async);
        phase->service = std::max(phase->service, (now() - time));
        if (!ok || !run.active()) break;
        monitor.observe_events();
        if (!busy && service.progress.next_wake_ns)
        {
            ++phase->waits;
            ok = pacing.idle(owner, monitor, service.progress.next_wake_ns);
        }
    }
    const Time stop = now();
    phase->cpu = owner_cpu() - cpu;
    phase->wall = stop - phase_start;
    const std::size_t extra = fixture.attempts - allocations;
    const bool closed = service.invoke(EExecutionEvent::connection_closing);
    const Time cancelled = now();
    const bool cancelled_ok = closed && transport.quiescent && (run.result() == ETestRunStatus::cancelled);
    const bool complete = service.invoke(EExecutionEvent::stop) && service.execution.complete();
    Instance::destroy(handle);
    const Time destroyed = now();
    producer.quit.store(true);
    thread.join();

    std::printf("rate=%u capacity_or_target=%u period_or_minreq=%u initial_credit=%u prime=%llu "
        "prepare_ms=%.3f first_consumption_ms=%.3f "
        "output_size=%zu start_attempts=%zu start_live_bytes=%llu steady_attempts=%zu "
        "total_attempts=%zu cumulative_requested_bytes=%zu retained_bytes=%llu\n",
        monitor.rate, monitor.target, monitor.period, monitor.initial,
        static_cast<unsigned long long>(monitor.prime), milliseconds(start - before),
        milliseconds(monitor.first_progress), sizeof(Output), allocations, static_cast<unsigned long long>(live),
        extra, fixture.attempts, fixture.bytes, static_cast<unsigned long long>(memory.get_live_allocated_bytes()));
    for (const SPhase& p : phases)
    {
        std::printf("%s wall_ms=%.3f owner_cpu_ms=%.3f turns=%llu waits=%llu gap_max_ms=%.3f "
            "service_max_ms=%.3f write_gap_max_ms=%.3f lead_min=%llu demand_max=%u frames=%llu events=%llu\n",
            p.name, milliseconds(p.wall), milliseconds(p.cpu), static_cast<unsigned long long>(p.turns),
            static_cast<unsigned long long>(p.waits), milliseconds(p.gap), milliseconds(p.service), milliseconds(p.writes_gap),
            static_cast<unsigned long long>(p.lead), p.demand, static_cast<unsigned long long>(p.frames),
            static_cast<unsigned long long>(p.events));
    }
    monitor.responses.report();
    std::printf("minutes=%u replacements_retired=%u generator_bytes=%zu\n", minutes, transport.retired, sizeof(generators));
    std::printf("publication_max_ms=%.3f busy_replies=%llu load_cpu_ms=%.3f cancel_ms=%.3f close_ms=%.3f "
        "stop_destroy_ms=%.3f stopped=%u quiescent_cancel=%u\n", milliseconds(producer.publication_lag),
        static_cast<unsigned long long>(transport.replies), milliseconds(producer.load_cpu),
        milliseconds(stopped ? cancelled - producer.stop_sent : 0u), milliseconds(monitor.close_time),
        milliseconds(destroyed - cancelled), unsigned(stopped), unsigned(cancelled_ok));
    return ok && stopped && cancelled_ok && complete && !producer.failed && memory.is_attribution_empty() &&
        (transport.replies == busy_turns) && (transport.retired == minutes) && monitor.first_progress;
}

#if MV_PLATFORM_LINUX
bool matches(const char* const name, const char* const value)
{
    const char* const actual = std::getenv(name);
    return actual && !std::strcmp(actual, value);
}

bool isolated(const bool alsa)
{
    const char* const path = std::getenv("PULSE_RUNTIME_PATH");
    if (!path || (*path != '/') || !matches("MORPHIC_PRIVATE_PULSE", "playback") ||
        !matches("PULSE_SINK", "morphic_private") || std::getenv("MORPHIC_AUDIO_ALSA_PCM"))
    {
        return false;
    }
    const std::string directory{ path };
    return matches("PULSE_SERVER", ("unix:" + directory + "/native").c_str()) &&
        (!alsa || matches("ALSA_CONFIG_PATH", (directory + "/alsa.conf").c_str()));
}
#endif
}

void audio_response_tests(tests::TTestContext& ctx)
{
    const SPlan longer{ 5u }, stability{ 30u };
    TEST_EXPECT(ctx, ((longer.changes == 1764u) && (stability.changes == 10780u) &&
        (longer.due[197] == ((70u * second) + (100u * ms))) &&
        (longer.due[687] == ((130u * second) + (137u * ms))) &&
        (stability.due.back() == (30u * minute))));
    const SPlan plan{ 1u };
    SResponses tracker{ plan };
    //  An earlier short write left frames through 2047 pending. A newer
    //  publication overtakes two unseen changes and the ungenerated first.
    TEST_EXPECT(ctx, (tracker.update(2048u, 0u, 1u, cheap) == 4u));
    tracker.accept(1024u, cheap + ms);
    TEST_EXPECT(ctx, (tracker.update(2048u, 0u, 4u, plan.due[3u]) == 4u));
    tracker.accept(2048u, plan.due[3u] + ms);
    TEST_EXPECT(ctx, (!tracker.delivered && (tracker.superseded == 3u) && (tracker.count == 1u)));

    //  This change has been generated, but backpressure stopped the write.
    //  A later change cannot erase it. Leave that later one pending at stop.
    TEST_EXPECT(ctx, (tracker.update(4096u, 0u, 5u, plan.due[4u]) == 16u));
    tracker.accept(2049u, plan.due[4u] + ms);
    tracker.accept(4096u, plan.due[4u] + (2u * ms));
    TEST_EXPECT(ctx, ((tracker.delivered == 1u) && (tracker.accepted[0].index == 4u) &&
        (tracker.samples[0] == (interval + ms)) && (tracker.count == 1u) && (tracker.pending[0].index == 5u)));
    TEST_EXPECT(ctx, ((plan.due[184u] - plan.due[183u]) == (second + interval)));
}

int qualify_audio(const char* const route, const unsigned minutes)
{
    COwnerWait owner;
    if (owner.initialise().code != EWaitError::none)
    {
        return 1;
    }
    tests::TAllocationFailureFixture fixture;
    memory::CMemoryAllocator allocator{ &fixture, &tests::allocate_with_failure, &tests::deallocate_test_memory };
    memory::CMemoryContext memory{ allocator };
    const tests::TMemoryContextScope scope{ &memory };
    std::printf("Audio qualification route=%s\n", route);
#if MV_PLATFORM_WINDOWS
    const bool simulated = !std::strcmp(route, "wasapi-script");
    if (!simulated && std::strcmp(route, "wasapi-silent"))
    {
        return 1;
    }
    tests::SWasapiDevice device;
    device.rate = 48000u;
    device.capacity = 1920u;
    device.verify_samples = false;
    audio::CWasapiOutput output{ owner.borrow(), simulated ? device.system() : audio::SWasapiSystem{} };
    const SPacing pacing{ simulated ? &device : nullptr };
    return (measure(owner, output, pacing, !simulated, memory, fixture, minutes) && device.clean()) ? 0 : 1;
#else
    const bool pulse = !std::strcmp(route, "private-pulse");
    const bool alsa = !std::strcmp(route, "private-alsa");
    if ((pulse || alsa) && !isolated(alsa))
    {
        return 1;
    }
    if (pulse || (!std::strcmp(route, "pulse-silent") && !std::getenv("MORPHIC_AUDIO_ALSA_PCM")))
    {
        audio::CPulseOutput output{ owner.borrow() };
        return measure(owner, output, {}, !pulse, memory, fixture, minutes) ? 0 : 1;
    }
    const char* const name = std::getenv("MORPHIC_AUDIO_ALSA_PCM");
    if (alsa || (!std::strcmp(route, "alsa-silent") && name && *name))
    {
        audio::CAlsaOutput output{ owner.borrow(), memory, alsa ? "morphic_private" : name };
        return measure(owner, output, {}, !alsa, memory, fixture, minutes) ? 0 : 1;
    }
    return 1;
#endif
}
