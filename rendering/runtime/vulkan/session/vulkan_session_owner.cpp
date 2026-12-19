
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_session_owner.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    09 Dec 26
//
//  Exact session admission, coherent surface refresh and independently retained replies.

#include "framework/system/system_ids.hpp"
#include <local_type_ids.hpp>
#include "runtime/vulkan/vulkan_peer.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include "platform/threading/awake_clock.hpp"

namespace rendering::vulkan
{

bool SSessionMessage::valid() const noexcept
{
    if ((size != sizeof(SSessionMessage)) || (version != 1u) || (kind > ESessionMessage::result_returned) ||
        flags || reserved || !instance || !device || !session || (outcome > static_cast<std::uint32_t>(ESessionOutcome::not_pending)))
    {
        return false;
    }
#if UINTPTR_MAX == UINT32_MAX
    if (pointer_padding) return false;
#endif
    if (kind == ESessionMessage::start)
    {
        return !outcome && descriptor && (descriptor_size == sizeof(SSessionStart));
    }
    if (kind == ESessionMessage::result)
    {
        return descriptor && (descriptor_size == sizeof(SSessionResult));
    }
    return !outcome && !descriptor && !descriptor_size;
}

static bool same_session(const SSessionMessage& a, const SSessionMessage& b) noexcept
{
    return (a.instance == b.instance) && (a.device == b.device) && (a.session == b.session);
}

static bool same_binding(const SSurfaceBinding& a, const SSurfaceBinding& b) noexcept
{
    return (a.provider == b.provider) && (a.window == b.window) && (a.surface == b.surface);
}

static bool same_configuration(const SSurfaceConfiguration& a, const SSurfaceConfiguration& b) noexcept
{
    return (a.format.format == b.format.format) && (a.format.colorSpace == b.format.colorSpace) &&
        (a.mode == b.mode) && (a.extent.width == b.extent.width) && (a.extent.height == b.extent.height) &&
        (a.images == b.images) && (a.transform == b.transform) && (a.alpha == b.alpha);
}

static std::uint64_t poll_deadline(const std::uint64_t now) noexcept
{
    constexpr std::uint64_t interval = 1000000u;
    return (now > (UINT64_MAX - interval)) ? UINT64_MAX : (now + interval);
}

void COwnerPeer::invocation_budget(const std::uint64_t duration) noexcept
{
    std::uint64_t now{};
    if (platform::threading::query_awake_nanoseconds(now).code != platform::threading::EWaitError::none)
    {
        m_invocation_deadline = 0u;
        return;
    }
    m_invocation_deadline = (duration > (UINT64_MAX - now)) ? UINT64_MAX : (now + duration);
}

void CSessionOwner::finish(const ESessionOutcome outcome) noexcept
{
    if (m_result.outcome == ESessionOutcome::success) m_result.outcome = outcome;
    m_query = {};
    if (m_native.pending())
    {
        m_native.close();
        m_phase = EPhase::native;
        m_poll_deadline = UINT64_MAX;
        return;
    }
    if (m_pin)
    {
        if (!m_owner.pipelines().release(m_request.resource))
        {
            m_result.outcome = ESessionOutcome::retained;
            m_phase = EPhase::retained;
            m_poll_deadline = UINT64_MAX;
            MV_LOG(error, "Vulkan session pin release unproved instance {} device {} session {} resource {}",
                m_tuple.instance, m_tuple.device, m_tuple.session, m_request.resource);
            return;
        }
        m_bundle = nullptr;
        m_pin = false;
    }
    if (m_reserved)
    {
        m_owner.release_workload(EPipelineKind::graphics_triangle);
        m_reserved = false;
    }
    m_result.session_cleanup_complete = 1u;
#if MV_PLATFORM_LINUX
    m_sample_due = UINT64_MAX;
#endif
    if (m_owner.m_session_fixture)
    {
        MV_LOG(info, "Vulkan session finished session {} resource {} native {} pinned {} reserved {}",
            m_tuple.session, m_request.resource, m_native.pending(), m_pin, m_owner.m_workload_reserved);
    }
    m_phase = EPhase::result;
    m_poll_deadline = UINT64_MAX;
}

void CSessionOwner::close(const ESessionOutcome outcome) noexcept
{
    if ((m_phase == EPhase::idle) || (m_phase == EPhase::result) || (m_phase == EPhase::retained))
    {
        return;
    }
    m_closed = true;
    finish(outcome);
}

void CSessionOwner::lost() noexcept
{
    m_lost = true;
    close();
}

bool CSessionOwner::retired() noexcept
{
    if (!m_lost || native_pending())
    {
        return false;
    }
    m_slot = m_busy_slot = -1;
    m_exposed = m_busy_exposed = false;
    m_phase = EPhase::idle;
    return true;
}

bool CSessionOwner::pending() const noexcept
{
    return (m_phase != EPhase::idle) || (m_busy_slot >= 0) || native_pending();
}

bool CSessionOwner::admit(const SSessionMessage& message, const SSessionStart& request) noexcept
{
    m_request = request;
    m_result.resource = request.resource;
    m_result.binding = request.binding;
    if (m_owner.device_draining())
    {
        finish(ESessionOutcome::closing);
        return true;
    }
    if ((request.version != 1u) || (request.size != sizeof(request)) || request.reserved || !request.resource ||
        !request.owner || !request.capture || !request.local)
    {
        finish(ESessionOutcome::invalid_request);
        return true;
    }
    m_bundle = m_owner.pipelines().acquire(request.resource);
    if (!m_bundle)
    {
        finish(ESessionOutcome::needs_prepare);
        return true;
    }
    m_pin = true;
    if (!same_binding(request.binding, m_bundle->surface) ||
        (m_bundle->device != message.device) || (m_bundle->instance != message.instance) ||
        (m_bundle->selected.owner != request.owner) || (m_bundle->selected.capture != request.capture) ||
        (m_bundle->selected.local != request.local))
    {
        finish(ESessionOutcome::needs_prepare);
        return true;
    }
    const SEnabledDeviceProfile& actual = m_owner.m_device.access().enabled;
    if (!m_owner.m_presentation_device.queue_count || !actual.swapchain_maintenance || (actual.maintenance == EMaintenance::none) ||
        !m_owner.m_device.queue(m_bundle->queues.graphics))
    {
        finish(ESessionOutcome::needs_setup);
        return true;
    }
    m_result.graphics_family = m_bundle->queues.graphics;
    m_result.present_family = m_bundle->queues.present;
    m_result.maintenance = actual.maintenance;
    if (!m_owner.reserve_workload(EPipelineKind::graphics_triangle))
    {
        finish(ESessionOutcome::busy);
        return true;
    }
    m_reserved = true;
#if MV_PLATFORM_LINUX
    m_checked_revision = m_checked_at = 0u;
    m_sample_number = 0u;
#endif
    if (m_owner.m_session_fixture)
    {
        MV_LOG(info, "Vulkan session admitted instance {} device {} session {} resource {} grant {} slot {} budget {}",
            message.instance, message.device, message.session, request.resource, m_owner.m_grant, m_slot, request.frame_budget);
        MV_LOG(info, "Vulkan session selection session {} owner {} capture {} local {} provider {} window {} surface {} revision {}",
            message.session, request.owner, request.capture, request.local, request.binding.provider, request.binding.window,
            request.binding.surface, request.binding.revision);
    }
    m_phase = EPhase::observe;
    return true;
}

bool CSessionOwner::receive(const threading::CErasedPodMsg& pod, const bool peer_closed) noexcept
{
    SSessionMessage message;
    const std::int32_t slot = pod.query_async_slot();
    if (m_lost || (slot < 0) || !pod.copy_payload_to(message) || !message.valid() || message.outcome)
    {
        return false;
    }
    if (message.kind == ESessionMessage::result_returned)
    {
        if ((slot == m_busy_slot) && same_session(message, m_busy_tuple) && m_busy_exposed)
        {
            m_returned_busy_slot = m_busy_slot;
            m_last_busy_tuple = m_busy_tuple;
            m_busy_slot = -1;
            m_busy_exposed = false;
            return true;
        }
        if ((slot != m_slot) || !same_session(message, m_tuple) || !m_exposed)
        {
            return false;
        }
        m_last_tuple = m_tuple;
        m_returned_slot = m_slot;
        if (m_owner.m_session_fixture)
        {
            MV_LOG(info, "Vulkan session returned instance {} device {} session {} slot {}",
                message.instance, message.device, message.session, slot);
        }
        m_exposed = false;
        m_slot = -1;
        m_phase = EPhase::idle;
        return true;
    }
    if ((message.kind == ESessionMessage::stop) || (message.kind == ESessionMessage::cancel))
    {
        if ((slot == m_slot) && same_session(message, m_tuple))
        {
            if (m_owner.m_session_fixture && !m_request.frame_budget)
            {
                MV_LOG(info, "Vulkan session stopping session {} slot {} cancelled {} accepted {}", message.session, slot,
                    (message.kind == ESessionMessage::cancel), m_result.accepted_presents);
            }
            close((message.kind == ESessionMessage::cancel) ? ESessionOutcome::cancelled : ESessionOutcome::success);
            return true;
        }
        if ((slot == m_busy_slot) && same_session(message, m_busy_tuple))
        {
            return true;
        }
        if ((slot == m_returned_busy_slot) && same_session(message, m_last_busy_tuple))
        {
            return true;
        }
        return (slot == m_returned_slot) && same_session(message, m_last_tuple);
    }
    if (peer_closed || (message.kind != ESessionMessage::start) || (slot <= m_last_slot) ||
        (message.session <= m_last_session) || (m_busy_slot >= 0) ||
        !m_owner.m_device.live() || (message.device != m_owner.m_generation) ||
        (message.instance != m_owner.m_device.access().instance))
    {
        return false;
    }
    m_last_slot = slot;
    m_last_session = message.session;
    if (m_phase != EPhase::idle)
    {
        m_busy_slot = slot;
        m_busy_tuple = message;
        m_busy_tuple.descriptor = nullptr;
        m_busy_result = {};
        m_busy_result.instance = message.instance;
        m_busy_result.device = message.device;
        m_busy_result.session = message.session;
        m_busy_result.outcome = ESessionOutcome::busy;
        m_busy_result.session_cleanup_complete = 1u;
        return true;
    }
    m_slot = slot;
    m_tuple = message;
    m_tuple.descriptor = nullptr;
    m_tuple.descriptor_size = 0u;
    m_result = {};
    m_result.instance = message.instance;
    m_result.device = message.device;
    m_result.session = message.session;
    m_closed = m_rebuilding = m_paused_outdated = m_have_rebuilt = false;
    m_refresh = false;
    m_wait_revision = 0u;
    m_query_attempts = 0u;
    m_phase = EPhase::observe;
    const SSessionStart* const request = static_cast<const SSessionStart*>(message.descriptor);
    // Local preparation can overtake a start already admitted by the peer.
    // Until its FIFO closure marker, the exact retained request still requires
    // a terminal/return conversation; admit() returns closing without native use.
    if ((request->size != sizeof(SSessionStart)) || (request->version != 1u))
    {
        finish(ESessionOutcome::invalid_request);
        return true;
    }
    return admit(message, *request);
}

bool CSessionOwner::service(const modules::CCommunication& communication, const connections::SToken token) noexcept
{
    if (m_lost) return true;
    const modules::SDestination destination{ modules::SDestination::EKind::connection, {}, token };
    const bool busy = (m_busy_slot >= 0) && !m_busy_exposed;
    if (!busy && ((m_phase != EPhase::result) || m_exposed))
    {
        return true;
    }
    SSessionMessage reply = busy ? m_busy_tuple : m_tuple;
    reply.kind = ESessionMessage::result;
    const SSessionResult& result = busy ? m_busy_result : m_result;
    reply.outcome = static_cast<std::uint32_t>(result.outcome);
    reply.descriptor = &result;
    reply.descriptor_size = sizeof(result);
    const modules::ESubmission sent = communication.submit(destination,
        threading::make_pod_message((busy ? m_busy_slot : m_slot), reply));
    if (modules::accepted(sent)) (busy ? m_busy_exposed : m_exposed) = true;
    return (sent == modules::ESubmission::accepted) || (sent == modules::ESubmission::busy);
}

bool CSessionOwner::query(bool& continuation) noexcept
{
    if (!m_query.finished())
    {
        continuation = true;
        if (!m_query.advance()) return false;
        if (!m_query.finished()) return true;
    }
    const SDeviceFailure& failure = m_query.failure();
    if ((failure.outcome != EDeviceOutcome::success) && (failure.outcome != EDeviceOutcome::ineligible))
    {
        MV_LOG_RICH(info, "Vulkan session surface query %s outcome %u has result %u result %d",
            failure.operation, static_cast<unsigned>(failure.outcome), failure.has_native, static_cast<int>(failure.native));
        ESessionOutcome outcome = ESessionOutcome::native_failed;
        if (failure.outcome == EDeviceOutcome::surface_lost)
        {
            m_owner.m_window.close();
            outcome = ESessionOutcome::surface_lost;
        }
        else if (failure.outcome == EDeviceOutcome::limit) outcome = ESessionOutcome::limit;
        else if (failure.outcome == EDeviceOutcome::dispatch_failed) outcome = ESessionOutcome::missing_entry;
        finish(outcome);
        continuation = true;
        return true;
    }
    platform::windows::SWindowSnapshot current;
    SSurfaceBinding binding;
    const platform::windows::EWindowRead read = m_owner.m_window.current_observation(current, binding);
    if (read == platform::windows::EWindowRead::retry)
    {
        std::uint64_t now{};
        if (platform::threading::query_awake_nanoseconds(now).code != platform::threading::EWaitError::none)
        {
            return false;
        }
        m_poll_deadline = poll_deadline(now);
        return true;
    }
    if ((read != platform::windows::EWindowRead::success) || !same_binding(binding, m_request.binding))
    {
        finish(ESessionOutcome::closing);
        continuation = true;
        return true;
    }
    if (binding.revision != m_binding.revision)
    {
        if (++m_query_attempts >= 3u) finish(ESessionOutcome::needs_setup);
        else
        {
            m_binding = binding;
            const SAccess& access = m_owner.m_owner.m_active->access();
            m_query = {};
            if (!m_query.begin(access, m_owner.m_device.plan().physical, m_owner.m_window.surface(), m_owner.m_presentation_device.queue_count,
                {}, 0u, binding)) finish(ESessionOutcome::needs_setup);
        }
        continuation = true;
        return true;
    }
    const SSurfaceEvidence& evidence = m_query.evidence();
    SDeviceQueues queues;
    SSurfaceConfiguration configuration;
    if ((failure.outcome == EDeviceOutcome::ineligible) ||
        (choose_device_queues(m_owner.m_presentation_facts, m_owner.m_presentation_device,
            (k_purpose_graphics | k_purpose_presentation), &evidence, queues) != EDeviceOutcome::success) ||
        !m_owner.m_device.queue(queues.graphics) || !m_owner.m_device.queue(queues.present) ||
        (choose_surface_configuration(m_owner.m_presentation_facts, m_owner.m_presentation_device, evidence, current, configuration) != EDeviceOutcome::success))
    {
        finish(ESessionOutcome::needs_setup);
    }
    else if (configuration.format.format != m_bundle->recipe.colour) finish(ESessionOutcome::needs_prepare);
    else if (configuration.images > 16u) finish(ESessionOutcome::limit);
    else if (configuration.drawable_pending)
    {
        //  Keep retiring work on an existing swapchain while waiting for
        //  drawability or a new surface observation, even at unchanged size.
        m_wait_revision = binding.revision;
        m_query_attempts = 0u;
        m_phase = EPhase::observe;
        return true;
    }
    else if (m_refresh)
    {
        m_refresh = false;
        m_phase = EPhase::native;
        m_snapshot = current;
        m_binding = binding;
        // The native session binds both queue handles and the swapchain sharing mode.
        if ((queues.graphics != m_result.graphics_family) || (queues.present != m_result.present_family) ||
            !same_configuration(configuration, m_configuration))
        {
            m_rebuilding = true;
            m_native.close();
        }
#if MV_PLATFORM_LINUX
        else if (m_owner.m_session_fixture && !m_request.frame_budget)
        {
            m_checked_revision = binding.revision;
            m_checked_at = m_result.accepted_presents;
        }
#endif
    }
    else if (m_paused_outdated && m_have_rebuilt && (queues.graphics == m_result.graphics_family) &&
        (queues.present == m_result.present_family) && same_configuration(configuration, m_last_rebuilt))
    {
        m_wait_revision = binding.revision;
        MV_LOG(info, "Vulkan session paused out of date session {} revision {}", m_tuple.session, m_wait_revision);
        m_phase = EPhase::observe;
        return true;
    }
    else
    {
        if (m_next_generation == UINT64_MAX)
        {
            finish(ESessionOutcome::exhausted);
            return true;
        }
        m_result.swapchain_generation = ++m_next_generation;
        m_configuration = configuration;
        m_snapshot = current;
        SSessionSetup setup;
        // Bound qualification output independently of the live session.
        constexpr std::uint64_t fixture_limit = 64u;
        setup.fixture = m_owner.m_session_fixture && (m_next_generation <= fixture_limit);
        setup.changes = setup.fixture && !m_request.frame_budget;
#if MV_PLATFORM_LINUX
        if (setup.changes)
        {
            m_checked_revision = binding.revision;
            m_checked_at = m_result.accepted_presents;
        }
#endif
        if (m_owner.m_session_fixture && (m_next_generation == (fixture_limit + 1u)))
        {
            MV_LOG(error, "Vulkan session fixture generation limit exceeded session {}", m_result.session);
        }
        m_fixture_checkpoint = setup.fixture ? (m_result.accepted_presents + 1u) : 0u;
        setup.access = m_owner.m_device.access();
        setup.surface = m_owner.m_window.surface();
        setup.queues = queues;
        m_result.graphics_family = queues.graphics;
        m_result.present_family = queues.present;
        setup.graphics = m_owner.m_device.queue(setup.queues.graphics);
        setup.present = m_owner.m_device.queue(setup.queues.present);
        setup.configuration = m_configuration;
        setup.pipeline = m_bundle->objects.pipeline;
        setup.render_pass = m_bundle->objects.render_pass;
        m_result.format = m_configuration.format.format;
        m_result.colour_space = m_configuration.format.colorSpace;
        m_result.extent = m_configuration.extent;
        m_result.binding = binding;
        if (m_rebuilding)
        {
            if (m_result.rebuilds == UINT64_MAX)
            {
                finish(ESessionOutcome::exhausted);
                return true;
            }
            ++m_result.rebuilds;
            m_last_rebuilt = m_configuration;
            m_have_rebuilt = true;
        }
        setup.rebuild_suboptimal = !m_have_rebuilt || !same_configuration(m_configuration, m_last_rebuilt);
        m_rebuilding = m_paused_outdated = false;
        if (!m_native.begin(setup, m_result)) finish(ESessionOutcome::needs_setup);
        else m_phase = EPhase::native;
    }
    continuation = true;
    return true;
}

std::uint64_t CSessionOwner::next_wake() const noexcept
{
    std::uint64_t now{};
    if (platform::threading::query_awake_nanoseconds(now).code != platform::threading::EWaitError::none)
    {
        return 0u;
    }
    std::uint64_t deadline = m_poll_deadline;
#if MV_PLATFORM_LINUX
    // Sampling requires a readable observation. A due sample must not
    // override a pending read retry or interrupt a surface query.
    if (!m_closed && (m_phase != EPhase::query) && (deadline == UINT64_MAX))
    {
        deadline = m_sample_due;
    }
#endif
    const std::uint64_t local = (deadline == UINT64_MAX) ? UINT64_MAX :
        ((deadline > now) ? (deadline - now) : 0u);
    return std::min(local, m_native.next_wake(now));
}

void CSessionOwner::native_failure() noexcept
{
    if (m_result.outcome == ESessionOutcome::device_lost)
    {
        m_owner.m_device_lost = true;
        m_owner.m_pipelines.drain();
    }
    if (m_result.outcome == ESessionOutcome::surface_lost) m_owner.m_window.close();
    if (!m_closed && ((m_result.first_failure.operation != ESessionCall::none) ||
        (m_result.cleanup_failure.operation != ESessionCall::none)))
    {
        close(m_result.outcome);
    }
}

bool CSessionOwner::progress(bool& continuation) noexcept
{
    if ((m_phase == EPhase::idle) || (m_phase == EPhase::result) || (m_phase == EPhase::retained))
    {
        return true;
    }
    std::uint64_t now{};
    if (platform::threading::query_awake_nanoseconds(now).code != platform::threading::EWaitError::none)
    {
        return false;
    }
    if (now >= m_owner.m_owner.m_invocation_deadline)
    {
        continuation = true;
        return true;
    }
    if (m_owner.m_window.closing() || m_owner.device_draining())
    {
        close();
    }
    if (m_phase == EPhase::result) return true;
    const bool observation_wait = (m_poll_deadline != UINT64_MAX) && (now < m_poll_deadline);
    if (m_native.pending() && ((m_phase != EPhase::native) || observation_wait))
    {
        const bool polled = m_native.completions(now, m_owner.m_owner.m_invocation_deadline);
        native_failure();
        if (polled)
        {
            // A separate invocation may advance the due observation/query or
            // cleanup. Never spend a second native call on that work here.
            continuation |= !observation_wait || m_closed;
            return true;
        }
    }
    if (observation_wait && !m_closed)
    {
        return true;
    }
    m_poll_deadline = UINT64_MAX;
    if (m_phase == EPhase::query) return query(continuation);
    bool admission = !m_closed && !m_lost;
    platform::windows::SWindowSnapshot snapshot;
    SSurfaceBinding binding;
    if (admission)
    {
        const platform::windows::EWindowRead read = m_owner.m_window.current_observation(snapshot, binding);
        if (read == platform::windows::EWindowRead::retry)
        {
            admission = false;
            m_poll_deadline = poll_deadline(now);
        }
        else if ((read != platform::windows::EWindowRead::success) || !same_binding(binding, m_request.binding)) close();
        else
        {
            admission = snapshot.drawable();
#if MV_PLATFORM_LINUX
            if (now >= m_sample_due)
            {
                m_sample_due = now + 250000000u;
                if (!sample_fixture(snapshot, now))
                {
                    MV_LOG(error, "Vulkan session sample failed session {}", m_result.session);
                    m_sample_due = UINT64_MAX;
                    close(ESessionOutcome::cancelled);
                    continuation = true;
                    return true;
                }
            }
#endif
            if ((m_phase == EPhase::native) && admission &&
                ((snapshot.pixel_width != m_snapshot.pixel_width) || (snapshot.pixel_height != m_snapshot.pixel_height)))
            {
                m_rebuilding = true;
                m_native.close();
                admission = false;
            }
            else if ((m_phase == EPhase::native) && admission && !m_rebuilding &&
                (binding.revision != m_binding.revision))
            {
                if (m_native.acquired())
                {
                    // A fresh query can remain unreadable indefinitely. Settle
                    // the acquired image/semaphore before pausing in that query.
                    m_rebuilding = true;
                    m_native.close();
                    admission = false;
                }
                else
                {
                    m_refresh = true;
                    m_query_attempts = 0u;
                    m_phase = EPhase::observe;
                }
            }
        }
    }
    if (m_phase == EPhase::observe)
    {
        if (!admission) return true;
        if (binding.revision == m_wait_revision)
        {
            return true;
        }
        m_wait_revision = 0u;
        m_snapshot = snapshot;
        m_binding = binding;
        const SAccess& access = m_owner.m_owner.m_active->access();
        m_query = {};
        if (!m_query.begin(access, m_owner.m_device.plan().physical, m_owner.m_window.surface(), m_owner.m_presentation_device.queue_count,
            {}, 0u, binding)) finish(ESessionOutcome::needs_setup);
        else m_phase = EPhase::query;
        continuation = true;
        return true;
    }
    if (m_phase == EPhase::native)
    {
        if (m_request.frame_budget && (m_result.accepted_presents >= m_request.frame_budget)) close(ESessionOutcome::success);
        if (!m_native.progress(now, (admission && !m_closed), continuation, m_owner.m_owner.m_invocation_deadline))
        {
            return false;
        }
        if (m_fixture_checkpoint && (m_result.accepted_presents == m_fixture_checkpoint))
        {
            m_fixture_checkpoint = 0u;
#if MV_PLATFORM_LINUX
            if (!m_owner.m_window.write_session_fixture(m_result))
            {
                MV_LOG(error, "Vulkan session window checkpoint failed session {}", m_result.session);
            }
            if (!m_request.frame_budget && !m_sample_number) m_sample_due = now;
#endif
            MV_LOG(info, "Vulkan session checkpoint session {} generation {} accepted {}",
                m_result.session, m_result.swapchain_generation, m_result.accepted_presents);
        }
        native_failure();
        if (!m_native.pending())
        {
            if (!m_closed && !m_lost && (m_result.outcome == ESessionOutcome::success) &&
                (m_rebuilding || m_native.rebuild_requested()))
            {
                m_paused_outdated = m_native.outdated() && m_have_rebuilt;
                m_rebuilding = true;
                m_phase = EPhase::observe;
                m_query_attempts = 0u;
            }
            else finish(m_result.outcome);
            continuation = true;
        }
    }
    return true;
}

}   // namespace rendering::vulkan
