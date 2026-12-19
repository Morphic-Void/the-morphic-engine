
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_device_owner.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    08 Dec 26
//
//  Serviced device preflight, exact grant drain and single-device replacement.

#include "framework/system/system_ids.hpp"
#include <local_type_ids.hpp>
#include "runtime/vulkan/vulkan_peer.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include <type_traits>

namespace rendering::vulkan
{

static bool valid_device_control(const EControl operation, const SDeviceRequest& request) noexcept
{
    if ((request.size != sizeof(SDeviceRequest)) || (request.version != 1u) || !request.instance || request.reserved ||
        (operation > EControl::status))
    {
        return false;
    }
    if ((operation == EControl::ensure) || (operation == EControl::transition))
    {
        return request.valid();
    }
    const SDeviceLimits defaults;
    return !request.purposes && !request.owner && !request.capture && !request.local &&
        (request.selection == EDeviceSelection::automatic) && !nonzero_identity(request.uuid, sizeof(request.uuid)) &&
        (std::memcmp(&request.limits, &defaults, sizeof(defaults)) == 0);
}

static bool presentation_instance(const SAccess& access) noexcept
{
    bool surface{}, native{}, capabilities{}, maintenance{};
#if MV_PLATFORM_WINDOWS
    constexpr const char* backend = "VK_KHR_win32_surface";
#else
    constexpr const char* backend = "VK_KHR_xcb_surface";
#endif
    if (!access.observations || (access.observations->enabled_count > 7u))
    {
        return false;
    }
    for (std::uint32_t i = 0u; i < access.observations->enabled_count; ++i)
    {
        const char* const name = access.observations->enabled[i];
        if (!name) return false;
        surface |= std::strcmp(name, VK_KHR_SURFACE_EXTENSION_NAME) == 0;
        native |= std::strcmp(name, backend) == 0;
        capabilities |= std::strcmp(name, VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME) == 0;
        maintenance |= (std::strcmp(name, VK_KHR_SURFACE_MAINTENANCE_1_EXTENSION_NAME) == 0) ||
            (std::strcmp(name, VK_EXT_SURFACE_MAINTENANCE_1_EXTENSION_NAME) == 0);
    }
    return surface && native && capabilities && maintenance;
}

void CDeviceOwner::describe() noexcept
{
    m_result.instance = m_owner.m_generation;
    m_result.generation = m_generation;
    m_result.previous = m_previous;
    m_result.operation = m_operation;
    m_result.old_retired = m_previous && (m_previous != m_generation);
    m_result.enabled = m_device.live() ? m_device.access().enabled : SEnabledDeviceProfile{};
    m_result.selected = {};
    const SDevicePlan& selected = m_plan.physical ? m_plan : m_device.plan();
    if (selected.physical)
    {
        m_result.selected.owner = selected.owner;
        m_result.selected.capture = selected.capture;
        m_result.selected.local = selected.local;
        std::memcpy(m_result.selected.uuid, selected.identity.deviceUUID, VK_UUID_SIZE);
        m_result.selected.luid_valid = selected.identity.deviceLUIDValid;
        if (selected.identity.deviceLUIDValid)
        {
            std::memcpy(m_result.selected.luid, selected.identity.deviceLUID, VK_LUID_SIZE);
            m_result.selected.node_mask = selected.identity.deviceNodeMask;
        }
    }
    m_result.provider = m_window.provider().value;
    m_result.window = m_window.window().value;
    m_result.surface = m_window.surface_generation();
    m_result.observation = m_window.snapshot().presentation_revision;
    m_result.window_status = static_cast<std::uint32_t>(m_window.service_status());
    const SDevicePlan& configuration = ((m_result.failure.outcome == EDeviceOutcome::success) && m_plan.physical) ? m_plan : m_device.plan();
    m_result.configuration = {};
    m_result.drawable_pending = 0u;
    if (m_result.surface && (configuration.binding.provider == m_result.provider) &&
        (configuration.binding.window == m_result.window) && (configuration.binding.surface == m_result.surface) &&
        (configuration.binding.revision == m_result.observation))
    {
        m_result.configuration = configuration.surface;
        m_result.drawable_pending = configuration.surface.drawable_pending;
    }
    m_result.cleanup_complete = pending_presentation() || !(m_provisional_window || m_lost_surface_cleanup) || !m_window.pending();
}

void CDeviceOwner::finish(const EDeviceOutcome outcome) noexcept
{
    m_recheck = {};
    if ((outcome == EDeviceOutcome::success) && m_plan.physical && (m_request.purposes & k_purpose_presentation))
    {
        // The selection borrow remains valid until result submission. An
        // intervening revision or close can still invalidate this success.
        m_result.failure.outcome = outcome;
        m_phase = EPhase::result;
        return;
    }
    m_selection.stop_reads();
    m_view = {};
    if ((outcome == EDeviceOutcome::cancelled) || (outcome == EDeviceOutcome::stale))
    {
        const std::uint32_t calls = m_result.failure.calls;
        m_result.failure = {};
        m_result.failure.calls = calls;
    }
    m_result.failure.outcome = outcome;
    if ((m_request.purposes & k_purpose_presentation) && m_window.closing() &&
        (m_window.pending() || m_provisional_window) && ((outcome == EDeviceOutcome::cancelled) || (outcome == m_window.outcome())))
    {
        m_result.failure.operation = m_window.operation();
        if (m_window.outcome() != EDeviceOutcome::success) m_result.failure.outcome = m_window.outcome();
    }
    if (((outcome == EDeviceOutcome::surface_lost) && (m_result.failure.native == VK_ERROR_SURFACE_LOST_KHR)) ||
        ((m_request.purposes & k_purpose_presentation) && m_window.closing() && m_window.pending()))
    {
        // Wait for serviced retirement on close or confirmed native loss.
        // A stale observation alone does not close a healthy session.
        m_lost_surface_cleanup = true;
        m_window.close();
    }
    else if (m_provisional_window && (outcome != EDeviceOutcome::success))
    {
        m_window.close();
    }
    else m_provisional_window = false;
    describe();
    m_phase = EPhase::result;
}

bool CDeviceOwner::begin(const EControl control, const SDeviceRequest& request) noexcept
{
    m_request = request;
    m_operation = control;
    m_previous = m_generation;
    m_result = {};
    m_plan = {};
    m_surface_facts = {};
    m_surface_device = {};
    m_cancelled = m_committed = m_cancel_seen = m_provisional_window = false;
    m_lost_surface_cleanup = false;
    if (m_closed || m_instance_drain) finish(EDeviceOutcome::cancelled);
    else if (!valid_device_control(control, request)) finish(EDeviceOutcome::invalid_request);
    else if (!m_owner.m_active || (request.instance != m_owner.m_generation) ||
        (request.device && (request.device != m_generation)))
    {
        finish(EDeviceOutcome::stale);
    }
    else if (control == EControl::status) finish(EDeviceOutcome::success);
    else if (((control == EControl::transition) || (control == EControl::retire)) && (!request.device || !m_device.live()))
    {
        finish(EDeviceOutcome::stale);
    }
    else if (control == EControl::retire)
    {
        m_committed = true;
        m_phase = EPhase::drain;
    }
    else if ((control == EControl::ensure) && device_draining()) finish(EDeviceOutcome::cancelled);
    else
    {
        const SAccess& access = m_owner.m_active->access();
        if ((request.purposes & k_purpose_presentation) && !presentation_instance(access))
        {
            finish(EDeviceOutcome::instance_transition_required);
        }
        else if ((m_view.link.token.value != m_owner.m_link.token.value) ||
            (m_view.link.local.value != m_owner.m_link.remote.value) ||
            (m_view.link.remote.value != m_owner.m_link.local.value) || (m_view.count > 64u))
        {
            finish(EDeviceOutcome::stale);
        }
        else m_phase = (request.purposes & k_purpose_presentation) ? EPhase::window : EPhase::select;
    }
    return true;
}

bool CDeviceOwner::device_draining() const noexcept
{
    return m_closed || m_instance_drain || m_committed || (m_device.live() && m_device_lost);
}

void CDeviceOwner::cancel() noexcept
{
    if (((m_phase != EPhase::idle) && (m_phase != EPhase::result)) || pending_presentation())
    {
        m_cancelled = true;
    }
}

void CDeviceOwner::close(const bool admission_closed) noexcept
{
    m_session.close();
    m_compute.close();
    if (admission_closed) m_pipelines.close();
    else m_pipelines.drain();
    m_closed |= admission_closed;
    cancel();
    m_selection.stop_reads();
    m_view = {};
    m_window.close(admission_closed);
}

void CDeviceOwner::lost() noexcept
{
    m_session.lost();
    m_compute.lost();
    m_pipelines.lost();
    m_lost = true;
    close(true);
    m_grant_output = false;
    if (!m_grant_exposed)
    {
        m_grant_slot = -1;
        m_grant = 0u;
        m_grant_reply = {};
    }
}

bool CDeviceOwner::retired() noexcept
{
    if (!m_lost || reading() || m_pipelines.unresolved_children() || m_session.native_pending() ||
        m_compute.native_pending())
    {
        return false;
    }
    if (!m_session.retired()) return false;
    if (!m_compute.retired()) return false;
    m_result_exposed = m_grant_exposed = false;
    m_grant_slot = m_control_slot = m_busy_slot = -1;
    m_grant = 0u;
    if (m_phase == EPhase::result) m_phase = EPhase::idle;
    return true;
}

bool CDeviceOwner::pending() const noexcept
{
    return (m_phase != EPhase::idle) || (m_grant_slot >= 0) || (m_busy_slot >= 0) ||
        m_window.pending() || m_pipelines.pending() || m_session.pending() || m_compute.pending() ||
        ((m_closed || m_instance_drain) && m_device.live());
}

bool CDeviceOwner::retains_instance() const noexcept
{
    return m_device.live() || m_window.pending() || m_session.native_pending() ||
        m_compute.native_pending() ||
        ((m_phase != EPhase::idle) && (m_phase != EPhase::result));
}

bool CDeviceOwner::drain_instance() noexcept
{
    m_instance_drain = true;
    close(false);
    return !retains_instance();
}

bool CDeviceOwner::retire_device() noexcept
{
    if ((m_grant_slot >= 0) || m_pipelines.unresolved_children() || m_session.native_pending() ||
        m_compute.native_pending())
    {
        return false;
    }
    if (!m_device.retire()) return false;
    m_presentation_facts = {};
    m_presentation_device = {};
    m_publication = {};
    m_generation = 0u;
    return true;
}

bool CDeviceOwner::host(const threading::CErasedPodMsg& message, bool& handled) noexcept
{
    handled = m_window.owns(message);
    return !handled || m_window.host(message);
}

bool CDeviceOwner::copy_surface_facts() noexcept
{
    if (!(m_request.purposes & k_purpose_presentation))
    {
        return true;
    }
    const SSelectionView* const view = &m_view;
    if (!view || !m_plan.local || (m_plan.local > view->count))
    {
        return false;
    }
    const SAuditFacts& facts = *view->facts;
    const SAuditDevice& device = facts.devices[m_plan.local - 1u];
    if ((device.queue_count > 256u) || (device.format_count > std::extent_v<decltype(k_audit_formats)>) ||
        !m_surface_facts.queues.resize(device.queue_count) || !m_surface_facts.formats.resize(device.format_count))
    {
        return false;
    }
    for (std::uint32_t i = 0u; i < device.queue_count; ++i) m_surface_facts.queues[i] = facts.queues[device.queue_first + i];
    for (std::uint32_t i = 0u; i < device.format_count; ++i) m_surface_facts.formats[i] = facts.formats[device.format_first + i];
    m_surface_device = device;
    m_surface_device.identity.pNext = nullptr;
    m_surface_device.driver.pNext = nullptr;
    m_surface_device.queue_first = m_surface_device.format_first = 0u;
    return true;
}

static bool matches_surface(const CWindowSession& window, const SSurfaceBinding& expected) noexcept
{
    const SSurfaceBinding current = window.binding();
    return window.ready() && window.surface() && (current.provider == expected.provider) &&
        (current.window == expected.window) && (current.surface == expected.surface);
}

bool CDeviceOwner::begin_recheck() noexcept
{
    if (!matches_surface(m_window, m_plan.binding))
    {
        finish(m_window.closing() ? EDeviceOutcome::cancelled : EDeviceOutcome::stale);
        return false;
    }
    m_recheck = {};
    m_surface_snapshot = m_window.snapshot();
    const SAccess& access = m_owner.m_active->access();
    if (!m_recheck.begin(access, m_plan.physical, m_window.surface(), m_surface_device.queue_count,
        m_request.limits, m_result.failure.calls, m_window.binding()))
    {
        finish(EDeviceOutcome::invalid_request);
        return false;
    }
    return true;
}

bool CDeviceOwner::recheck(bool& complete) noexcept
{
    complete = false;
    if (!m_recheck.finished())
    {
        if (!m_recheck.advance()) return false;
        if (!m_recheck.finished() || (m_recheck.failure().outcome == EDeviceOutcome::success) ||
            (m_recheck.failure().outcome == EDeviceOutcome::ineligible))
        {
            return true;
        }
    }
    m_result.failure = m_recheck.failure();
    if ((m_result.failure.outcome != EDeviceOutcome::success) && (m_result.failure.outcome != EDeviceOutcome::ineligible))
    {
        finish(m_result.failure.outcome);
        return true;
    }
    const SSurfaceBinding binding = m_window.binding();
    const SSurfaceEvidence& evidence = m_recheck.evidence();
    if (!matches_surface(m_window, evidence.binding))
    {
        finish(m_window.closing() ? EDeviceOutcome::cancelled : EDeviceOutcome::stale);
        return true;
    }
    if (binding.revision != evidence.binding.revision)
    {
        // The cumulative native-call limit also bounds restarts on revision changes.
        (void)begin_recheck();
        return true;
    }
    if (m_result.failure.outcome == EDeviceOutcome::ineligible)
    {
        finish(EDeviceOutcome::ineligible);
        return true;
    }
    EDeviceOutcome outcome = choose_device_queues(m_surface_facts, m_surface_device, m_request.purposes, &evidence, m_plan.enabled.queues);
    if (outcome == EDeviceOutcome::success)
    {
        outcome = choose_surface_configuration(m_surface_facts, m_surface_device, evidence, m_surface_snapshot, m_plan.surface);
    }
    if (outcome != EDeviceOutcome::success)
    {
        finish(outcome);
        return true;
    }
    m_plan.binding = evidence.binding;
    if (m_fixture && (m_committed || ((m_operation == EControl::ensure) && m_device.live())) &&
        !m_window.write_fixture(m_control_slot, m_surface_facts, m_surface_device, evidence, m_plan))
    {
        MV_LOG(warning, "Vulkan device fixture could not record slot {}", m_control_slot);
    }
    m_recheck = {};
    complete = true;
    return true;
}

bool CDeviceOwner::pending_presentation() const noexcept
{
    return (m_phase == EPhase::result) && !m_result_exposed && (m_request.purposes & k_purpose_presentation) &&
        (m_result.failure.outcome == EDeviceOutcome::success) && m_plan.physical;
}

bool CDeviceOwner::progress(bool& continuation) noexcept
{
    if (m_dependency && !m_window.progress(m_communication, *m_dependency, continuation))
    {
        return false;
    }
    if (device_draining() || m_window.closing()) m_session.close();
    if (!m_session.progress(continuation)) return false;
    if (!m_compute.progress(continuation)) return false;
    if (pending_presentation() && (m_cancelled || m_window.closing() ||
        (m_window.open() && (m_window.binding().revision != m_plan.binding.revision))))
    {
        // A successful device is still private until its result is accepted.
        m_phase = m_committed ? EPhase::created : EPhase::preflight;
        if (m_committed) m_generation = 0u;
        continuation = true;
    }
    if ((m_operation == EControl::ensure) && !m_committed && (m_phase != EPhase::idle) &&
        (m_phase != EPhase::result) && device_draining())
    {
        finish(EDeviceOutcome::cancelled);
        continuation = true;
    }
    if ((m_window.pending() || m_provisional_window) && m_window.closing() && (m_request.purposes & k_purpose_presentation) &&
        (m_phase != EPhase::idle) && (m_phase != EPhase::result))
    {
        if (m_committed) m_cancelled = true;
        else finish(EDeviceOutcome::cancelled);
        continuation = true;
    }
    if (m_cancelled && (!m_committed || (m_phase == EPhase::select)) &&
        (m_phase != EPhase::idle) && (m_phase != EPhase::result))
    {
        finish(EDeviceOutcome::cancelled);
        continuation = true;
    }
    const bool presentation = (m_request.purposes & k_purpose_presentation) != 0u;
    if (presentation && !m_cancelled && (m_phase != EPhase::idle) && (m_phase != EPhase::result) &&
        (m_phase != EPhase::window) && (m_phase != EPhase::drain))
    {
        if (!m_window.open()) return true;
        // A changed observation can change the winner, even if the previous
        // candidate still qualifies. Retain the original call budget.
        if (m_selection.reading() && (m_selection.revision() != m_window.binding().revision))
        {
            if (m_phase == EPhase::created)
            {
                if (!retire_device()) return false;
            }
            m_result.failure.calls = std::max(m_selection.calls(), m_result.failure.calls);
            if ((m_phase == EPhase::preflight_query) || (m_phase == EPhase::rechecking))
            {
                m_result.failure.calls = std::max(m_result.failure.calls, m_recheck.failure().calls);
            }
            m_selection.stop_reads();
            m_recheck = {};
            m_plan = {};
            m_phase = EPhase::select;
        }
    }
    switch (m_phase)
    {
        case EPhase::window:
        {
            if (!m_window.pending())
            {
                const EDeviceOutcome outcome = m_window.begin();
                if (outcome != EDeviceOutcome::success)
                {
                    finish(outcome);
                    break;
                }
                m_provisional_window = true;
                continuation = true;
            }
            if (m_window.closing())
            {
                finish(EDeviceOutcome::cancelled);
                break;
            }
            if (!m_window.ready()) break;
#if MV_PLATFORM_LINUX
            if (!m_window.verify_client(continuation))
            {
                if (m_window.closing())
                {
                    m_result.failure.operation = m_window.operation();
                    finish(m_window.outcome());
                    continuation = true;
                }
                break;
            }
#endif
            const SAccess& access = m_owner.m_active->access();
            if (!m_window.refresh(continuation)) return false;
            if (!m_window.open())
            {
                continuation |= m_window.closing();
                break;
            }
            const EDeviceOutcome outcome = m_window.create_surface(access, m_owner.m_generation);
            if (outcome == EDeviceOutcome::busy)
            {
                continuation |= m_window.closing();
                break;
            }
            if (outcome != EDeviceOutcome::success)
            {
                m_result.failure.native = m_window.native_result();
                m_result.failure.has_native = (outcome == EDeviceOutcome::creation_failed) || (outcome == EDeviceOutcome::surface_lost);
                m_result.failure.operation = m_window.operation();
                finish(outcome);
            }
            else
            {
                m_phase = EPhase::select;
                if (!m_window.refresh(continuation)) return false;
            }
            continuation = true;
            break;
        }
        case EPhase::select:
        {
            if (!m_selection.reading())
            {
                const SAccess& access = m_owner.m_active->access();
                if (!m_selection.begin(access, m_view, m_request, m_window.surface(), m_window.snapshot(), m_window.binding(),
                    m_result.failure.calls))
                {
                    finish(EDeviceOutcome::invalid_request);
                    break;
                }
            }
            if (!m_selection.finished())
            {
                if (!m_selection.advance()) return false;
                if (presentation && m_selection.finished() &&
                    ((m_selection.failure().outcome == EDeviceOutcome::success) ||
                        (m_selection.failure().outcome == EDeviceOutcome::absent) ||
                        (m_selection.failure().outcome == EDeviceOutcome::ineligible)))
                {
                    continuation = true;
                    break;
                }
            }
            if (m_selection.finished())
            {
                m_result.failure = m_selection.failure();
                m_result.candidate_count = m_selection.record_count();
                std::memcpy(m_result.candidates, m_selection.records(), sizeof(m_result.candidates));
                m_plan = m_selection.plan();
                if ((m_result.failure.outcome == EDeviceOutcome::success) && !copy_surface_facts())
                {
                    m_result.failure.outcome = EDeviceOutcome::allocation_failed;
                    m_result.failure.operation = "retained surface preflight facts";
                }
                if (!presentation)
                {
                    m_selection.stop_reads();
                    m_view = {};
                }
                if (m_result.failure.outcome != EDeviceOutcome::success) finish(m_result.failure.outcome);
                else if (m_request.purposes & k_purpose_presentation)
                {
                    if (begin_recheck()) m_phase = m_committed ? EPhase::rechecking : EPhase::preflight_query;
                }
                else m_phase = EPhase::preflight;
            }
            continuation = true;
            break;
        }
        case EPhase::preflight_query:
        case EPhase::rechecking:
        {
            if (m_cancelled || m_closed || m_instance_drain)
            {
                finish(EDeviceOutcome::cancelled);
                continuation = true;
                break;
            }
            const bool preflight = m_phase == EPhase::preflight_query;
            bool complete{};
            if (!recheck(complete)) return false;
            if (complete) m_phase = preflight ? EPhase::preflight : EPhase::create;
            continuation = true;
            break;
        }
        case EPhase::preflight:
        {
            // A publication can arrive between completing the query and committing.
            if ((m_request.purposes & k_purpose_presentation) && (m_window.binding().revision != m_plan.binding.revision))
            {
                if (begin_recheck()) m_phase = EPhase::preflight_query;
            }
            else if ((m_operation == EControl::ensure) && m_device.live())
            {
                const bool sufficient = (m_device.plan().physical == m_plan.physical) &&
                    enabled_device_satisfies(m_device.access().enabled, m_plan.enabled);
                finish(sufficient ? EDeviceOutcome::success : EDeviceOutcome::device_transition_required);
            }
            else if (m_next_generation == UINT64_MAX) finish(EDeviceOutcome::exhausted);
            else
            {
                m_committed = true;
                if (m_session_fixture && (m_operation == EControl::transition))
                {
                    MV_LOG(info, "Vulkan transition committed instance {} device {} slot {} grant {} resource {} active {}",
                        m_request.instance, m_generation, m_control_slot, m_grant, m_pipelines.current(), m_session.native_pending());
                }
                m_phase = EPhase::drain;
            }
            continuation = true;
            break;
        }
        case EPhase::drain:
        {
            if ((m_grant_slot >= 0) || m_pipelines.unresolved_children() || m_session.native_pending() ||
                m_compute.native_pending())
            {
                break;
            }
            if (!retire_device()) return false;
            if (m_cancelled || (m_operation == EControl::retire))
            {
                finish(m_cancelled ? EDeviceOutcome::cancelled : EDeviceOutcome::success);
            }
            else m_phase = (m_request.purposes & k_purpose_presentation) ? EPhase::recheck : EPhase::create;
            continuation = true;
            break;
        }
        case EPhase::recheck:
        {
            if (m_cancelled || m_closed || m_instance_drain) finish(EDeviceOutcome::cancelled);
            else if (begin_recheck()) m_phase = EPhase::rechecking;
            continuation = true;
            break;
        }
        case EPhase::create:
        {
            if (m_cancelled || m_closed || m_instance_drain)
            {
                finish(EDeviceOutcome::cancelled);
            }
            else if (m_next_generation == UINT64_MAX) finish(EDeviceOutcome::exhausted);
            else if (presentation && !matches_surface(m_window, m_plan.binding))
            {
                finish(m_window.closing() ? EDeviceOutcome::cancelled : EDeviceOutcome::stale);
            }
            else if ((m_request.purposes & k_purpose_presentation) && (m_window.binding().revision != m_plan.binding.revision))
            {
                if (begin_recheck()) m_phase = EPhase::rechecking;
            }
            else
            {
                const SAccess& access = m_owner.m_active->access();
                const EDeviceOutcome outcome = m_device.create(access, m_plan, ++m_next_generation);
                const std::uint32_t calls = m_result.failure.calls;
                m_result.failure = m_device.failure();
                m_result.failure.calls = calls;
                if (outcome != EDeviceOutcome::success) finish(outcome);
                else
                {
                    m_phase = EPhase::created;
                    if (presentation && !m_window.refresh(continuation))
                    {
                        return false;
                    }
                }
            }
            continuation = true;
            break;
        }
        case EPhase::created:
        {
            if (m_cancelled || m_closed || m_instance_drain)
            {
                if (!retire_device()) return false;
                finish(EDeviceOutcome::cancelled);
            }
            else
            {
                m_generation = m_device.access().generation;
                m_device_lost = false;
                finish(EDeviceOutcome::success);
            }
            continuation = true;
            break;
        }
        case EPhase::result:
        {
            if (m_lost && !m_owner.m_link.token.value)
            {
                m_phase = EPhase::idle;
                m_control_slot = -1;
            }
            break;
        }
        case EPhase::idle:
        {
            break;
        }
    }
    if ((m_closed || m_instance_drain || m_device_lost) && (m_grant_slot < 0) && !m_pipelines.unresolved_children() &&
        !m_session.native_pending() && !m_compute.native_pending() && m_device.live() &&
        ((m_phase == EPhase::idle) || (m_phase == EPhase::result)))
    {
        if (!retire_device()) return false;
        continuation = true;
    }
    if (m_window.closing() && !m_session.native_pending() && m_window.native_pending())
    {
        if (!m_window.retire_surface()) return false;
        continuation = true;
    }
    //  An explicit instance transition may reuse this helper after the old
    //  dependencies are completely retired; the close flag itself never reopens.
    if (m_instance_drain && !retains_instance()) m_instance_drain = false;
    return true;
}

bool CDeviceOwner::grant(const std::int32_t slot, const SDeviceMessage& request) noexcept
{
    if ((m_grant_slot >= 0) || (slot <= m_last_grant_slot) || request.descriptor || request.descriptor_size || request.grant || request.outcome)
    {
        return false;
    }
    m_last_grant_slot = m_grant_slot = slot;
    m_grant_reply = request;
    m_grant_reply.kind = EDeviceMessage::grant;
    EDeviceOutcome outcome = EDeviceOutcome::success;
    if (device_draining()) outcome = EDeviceOutcome::cancelled;
    else if (m_pipelines.unresolved_children()) outcome = EDeviceOutcome::busy;
    else if (!m_generation || (request.generation != m_generation) || (request.instance != m_device.access().instance)) outcome = EDeviceOutcome::stale;
    else if (m_next_grant == UINT64_MAX) outcome = EDeviceOutcome::exhausted;
    else
    {
        m_grant = ++m_next_grant;
        m_grant_reply.grant = m_grant;
        m_publication = m_device.access();
        m_publication.children = &m_children;
        m_grant_reply.descriptor = &m_publication;
        m_grant_reply.descriptor_size = sizeof(SDeviceAccess);
    }
    m_grant_reply.outcome = static_cast<std::uint32_t>(outcome);
    m_grant_output = true;
    m_grant_closing = false;
    return true;
}

bool CDeviceOwner::receive(const threading::CErasedPodMsg& pod, const bool peer_closed) noexcept
{
    SDeviceMessage message;
    const std::int32_t slot = pod.query_async_slot();
    if (m_lost || (slot < 0) || !pod.copy_payload_to(message) || !message.valid_layout() || message.outcome)
    {
        return false;
    }
    if (message.kind == EDeviceMessage::returned)
    {
        if (!m_grant_exposed || (slot != m_grant_slot) || (message.instance != m_grant_reply.instance) ||
            (message.generation != m_generation) || (message.grant != m_grant) || message.descriptor || message.descriptor_size)
        {
            return false;
        }
        m_grant_exposed = false;
        MV_LOG(info, "Vulkan device consumed return token {} instance {} device {} grant {}", m_owner.m_link.token.value,
            message.instance, message.generation, message.grant);
        m_grant_slot = -1;
        m_grant = 0u;
        return true;
    }
    if (message.kind == EDeviceMessage::result_returned)
    {
        if (!m_result_exposed || (slot != m_control_slot) || (message.control != m_operation) ||
            (message.instance != m_result.instance) || (message.generation != m_result.generation) ||
            message.grant || message.descriptor || message.descriptor_size)
        {
            return false;
        }
        m_result_exposed = false;
        m_late_cancel_slot = m_cancel_seen ? -1 : m_control_slot;
        m_control_slot = -1;
        m_phase = EPhase::idle;
        m_committed = false;
        return true;
    }
    if (message.kind == EDeviceMessage::cancel)
    {
        if (message.instance || message.generation || message.grant || message.descriptor || message.descriptor_size)
        {
            return false;
        }
        if ((slot == m_busy_slot) && !m_busy_cancel_seen)
        {
            m_busy_cancel_seen = true;
            return true;
        }
        if (slot == m_late_busy_cancel_slot)
        {
            m_late_busy_cancel_slot = -1;
            return true;
        }
        if (slot == m_late_cancel_slot)
        {
            m_late_cancel_slot = -1;
            return true;
        }
        if ((slot != m_control_slot) || m_cancel_seen)
        {
            return false;
        }
        m_cancel_seen = true;
        cancel();
        return true;
    }
    if (peer_closed) return false;
    if (message.kind == EDeviceMessage::access)
    {
        return grant(slot, message);
    }
    if ((message.kind != EDeviceMessage::control) || (slot <= m_last_control_slot) || message.grant ||
        !message.descriptor || (message.descriptor_size != sizeof(SDeviceControl)))
    {
        return false;
    }
    m_last_control_slot = slot;
    if (m_phase != EPhase::idle)
    {
        if (m_busy_slot >= 0) return false;
        m_busy_slot = slot;
        m_busy_cancel_seen = false;
        m_busy_reply = {};
        m_busy_reply.kind = EDeviceMessage::result;
        m_busy_reply.control = message.control;
        m_busy_reply.outcome = static_cast<std::uint32_t>(EDeviceOutcome::busy);
        m_busy_reply.instance = message.instance;
        m_busy_reply.generation = m_generation;
        return true;
    }
    const auto* const setup = static_cast<const SDeviceControl*>(message.descriptor);
    const SDeviceRequest* const request = &setup->request;
    m_control_slot = slot;
    if ((request->size != sizeof(SDeviceRequest)) || (request->version != 1u))
    {
        SDeviceRequest invalid;
        invalid.size = 0u;
        return begin(message.control, invalid);
    }
    if ((message.instance != request->instance) || (message.generation != request->device))
    {
        return false;
    }
    m_fixture = setup->fixture;
    m_session_fixture = setup->session_fixture;
    m_view = setup->selection;
    return begin(message.control, *request);
}

bool CDeviceOwner::service(const modules::CCommunication& communication, const connections::SToken token, CPlatformDependency& dependency) noexcept
{
    if (!m_session.service(communication, token)) return false;
    if (!m_compute.service(communication, token))
    {
        return false;
    }
    if (!m_pipelines.service(communication, token))
    {
        return false;
    }
    m_dependency = &dependency;
    const modules::SDestination destination{ modules::SDestination::EKind::connection, {}, token };
    if (m_busy_slot >= 0)
    {
        const modules::ESubmission sent = communication.submit(destination, threading::make_pod_message(m_busy_slot, m_busy_reply));
        if (sent == modules::ESubmission::busy) return true;
        if (modules::accepted(sent))
        {
            m_late_busy_cancel_slot = m_busy_cancel_seen ? -1 : m_busy_slot;
            m_busy_slot = -1;
        }
        if (sent != modules::ESubmission::accepted)
        {
            return false;
        }
    }
    // Only the explicit close fixture holds a status reply until its local
    // creator session is fully retired. Keep servicing grant and Host traffic.
    const bool awaiting_close = (m_fixture || m_session_fixture) && (m_operation == EControl::status) &&
        (m_result.failure.outcome == EDeviceOutcome::success) && m_window.pending() && !m_closed && !m_cancel_seen;
    if ((m_phase == EPhase::result) && !m_result_exposed && (m_control_slot >= 0) && !awaiting_close)
    {
        const bool publish_surface = pending_presentation();
        if (publish_surface)
        {
            bool more{};
            if (!m_window.refresh(more)) return false;
            if (m_cancelled || !m_window.open() || (m_window.binding().revision != m_plan.binding.revision))
            {
                return true;
            }
        }
        describe();
        if (m_result.cleanup_complete)
        {
            SDeviceMessage message;
            message.kind = EDeviceMessage::result;
            message.control = m_operation;
            message.instance = m_result.instance;
            message.generation = m_result.generation;
            message.outcome = static_cast<std::uint32_t>(m_result.failure.outcome);
            message.descriptor = &m_result;
            message.descriptor_size = sizeof(SDeviceResult);
            const modules::ESubmission sent = communication.submit(destination, threading::make_pod_message(m_control_slot, message));
            if (sent == modules::ESubmission::busy)
            {
                return true;
            }
            m_result_exposed = modules::accepted(sent);
            if (m_result_exposed)
            {
                if (publish_surface)
                {
                    m_selection.stop_reads();
                    m_view = {};
                    m_provisional_window = false;
                    m_presentation_facts = std::move(m_surface_facts);
                    m_presentation_device = m_surface_device;
                }
                MV_LOG(info, "Vulkan device terminal token {} slot {} outcome {} instance {} device {} previous {} old retired {} cleanup {}",
                    token.value, m_control_slot, message.outcome, m_result.instance, m_result.generation,
                    m_result.previous, m_result.old_retired, m_result.cleanup_complete);
            }
            if (sent != modules::ESubmission::accepted)
            {
                return false;
            }
        }
    }
    if (m_grant_output)
    {
        const modules::ESubmission sent = communication.submit(destination, threading::make_pod_message(m_grant_slot, m_grant_reply));
        if (sent == modules::ESubmission::busy) return true;
        if (modules::accepted(sent))
        {
            m_grant_output = false;
            m_grant_exposed = m_grant != 0u;
            if (m_grant_exposed)
            {
                MV_LOG(info, "Vulkan device published grant token {} instance {} device {} grant {}", token.value,
                    m_grant_reply.instance, m_grant_reply.generation, m_grant);
            }
            if (!m_grant_exposed) m_grant_slot = -1;
        }
        if (sent != modules::ESubmission::accepted)
        {
            return false;
        }
    }
    if (m_grant_exposed && device_draining() && !m_grant_closing)
    {
        SDeviceMessage message = m_grant_reply;
        message.kind = EDeviceMessage::closing;
        message.descriptor = nullptr;
        message.descriptor_size = 0u;
        const modules::ESubmission sent = communication.submit(destination, threading::make_pod_message(m_grant_slot, message));
        m_grant_closing = modules::accepted(sent);
        return (sent == modules::ESubmission::accepted) || (sent == modules::ESubmission::busy);
    }
    return true;
}

std::uint64_t CDeviceOwner::next_wake() const noexcept
{
    if (pending_presentation() && (m_cancelled || m_window.closing() ||
        (m_window.open() && (m_window.binding().revision != m_plan.binding.revision))))
    {
        return 0u;
    }
    return std::min(std::min(m_window.next_wake(), m_session.next_wake()), m_compute.next_wake());
}

bool CDeviceOwner::reserve_workload(const EPipelineKind kind) noexcept
{
    if (m_workload_reserved || m_lost || device_draining())
    {
        return false;
    }
    m_workload_kind = kind;
    m_workload_reserved = true;
    return true;
}

void CDeviceOwner::release_workload(const EPipelineKind kind) noexcept
{
    if (m_workload_reserved && (m_workload_kind == kind)) m_workload_reserved = false;
}

}   //  namespace rendering::vulkan
