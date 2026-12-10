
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
#include "runtime/vulkan_peer.hpp"
#include "framework/module/TExecutionInstance.hpp"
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
    bool surface{}, windows{}, capabilities{}, maintenance{};
    if (!access.observations || (access.observations->enabled_count > 7u))
    {
        return false;
    }
    for (std::uint32_t i = 0u; i < access.observations->enabled_count; ++i)
    {
        const char* const name = access.observations->enabled[i];
        if (!name) return false;
        surface |= std::strcmp(name, VK_KHR_SURFACE_EXTENSION_NAME) == 0;
        windows |= std::strcmp(name, "VK_KHR_win32_surface") == 0;
        capabilities |= std::strcmp(name, VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME) == 0;
        maintenance |= (std::strcmp(name, VK_KHR_SURFACE_MAINTENANCE_1_EXTENSION_NAME) == 0) ||
            (std::strcmp(name, VK_EXT_SURFACE_MAINTENANCE_1_EXTENSION_NAME) == 0);
    }
    return surface && windows && capabilities && maintenance;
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
    m_result.observation = m_window.snapshot().revision;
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
    m_result.cleanup_complete = !m_owner.selection_pending() &&
        (!(m_provisional_window || m_lost_surface_cleanup) || !m_window.pending());
}

void CDeviceOwner::finish(const EDeviceOutcome outcome) noexcept
{
    if ((outcome == EDeviceOutcome::success) && (m_operation == EControl::ensure))
    {
        m_session.ensured(m_plan, m_control_epoch);
        m_compute.ensured(m_plan, m_control_compute_epoch);
    }
    m_selection.stop_reads();
    m_recheck = {};
    m_owner.return_selection();
    m_result.failure.outcome = outcome;
    if ((outcome == EDeviceOutcome::surface_lost) && (m_result.failure.native == VK_ERROR_SURFACE_LOST_KHR))
    {
        //  Confirmed native loss invalidates this surface. Stage 1 retires the
        //  session through its existing serviced path; only explicit setup may
        //  replace it. A stale binding/observation alone never triggers this rule.
        m_lost_surface_cleanup = true;
        m_window.close();
        m_window_drain = m_device.live() && (m_device.access().enabled.purposes & k_purpose_presentation) &&
            !m_independent_admission;
    }
    else if (m_provisional_window && (outcome != EDeviceOutcome::success) && (!m_committed || !m_previous)) m_window.close();
    else m_provisional_window = false;
    describe();
    m_phase = EPhase::result;
}

bool CDeviceOwner::begin(const EControl control, const SDeviceRequest& request) noexcept
{
    m_request = request;
    m_operation = control;
    if ((control == EControl::ensure) || (control == EControl::transition)) m_session.ensure_started();
    if ((control == EControl::ensure) || (control == EControl::transition)) m_compute.ensure_started();
    m_control_epoch = m_session.ensure_admissible() ? m_session.epoch() : 0u;
    m_control_compute_epoch = execution_gate_pending(k_execution_compute) ? 0u : m_compute.epoch();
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
        const SAccess& access = modules::TExecutionInstance<CInstance>::get(m_owner.m_active)->access();
        if ((request.purposes & k_purpose_presentation) && !presentation_instance(access))
        {
            finish(EDeviceOutcome::instance_transition_required);
        }
        else m_phase = EPhase::pin;
    }
    return true;
}

bool CDeviceOwner::device_draining() const noexcept
{
    return m_device.live() && (m_window_drain || (m_grant_closing &&
        (m_grant_reply.instance == m_owner.m_generation) && (m_grant_reply.generation == m_generation)));
}

void CDeviceOwner::cancel() noexcept
{
    if ((m_phase != EPhase::idle) && (m_phase != EPhase::result)) m_cancelled = true;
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
    m_owner.return_selection();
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
    m_gate_pending = false;
    m_gate_slot = -1;
    m_result_exposed = m_grant_exposed = false;
    m_grant_slot = m_control_slot = m_busy_slot = -1;
    m_grant = 0u;
    if (m_phase == EPhase::result) m_phase = EPhase::idle;
    return true;
}

bool CDeviceOwner::pending() const noexcept
{
    return (m_phase != EPhase::idle) || (m_grant_slot >= 0) || (m_busy_slot >= 0) ||
        m_window.pending() || m_pipelines.pending() || m_session.pending() || m_compute.pending() || m_gate_pending ||
        ((m_closed || m_instance_drain) && m_device.live());
}

bool CDeviceOwner::retains_instance() const noexcept
{
    return m_device.live() || m_window.pending() || m_window.surface() || m_session.native_pending() ||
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
    m_generation = 0u;
    m_independent_admission = false;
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
    const SSelectionView* const view = m_owner.selection();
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

bool CDeviceOwner::begin_recheck() noexcept
{
    const SSurfaceBinding binding = m_window.binding();
    if (!m_window.ready() || !m_window.surface() || (binding.provider != m_plan.binding.provider) ||
        (binding.window != m_plan.binding.window) || (binding.surface != m_plan.binding.surface))
    {
        finish(EDeviceOutcome::surface_lost);
        return false;
    }
    m_recheck = {};
    m_surface_snapshot = m_window.snapshot();
    const SAccess& access = modules::TExecutionInstance<CInstance>::get(m_owner.m_active)->access();
    if (!m_recheck.begin(access, m_plan.physical, m_window.surface(), m_surface_device.queue_count,
        m_request.limits, m_result.failure.calls, binding))
    {
        finish(EDeviceOutcome::invalid_request);
        return false;
    }
    return true;
}

bool CDeviceOwner::recheck(bool& complete) noexcept
{
    complete = false;
    if (!m_recheck.finished()) return m_recheck.advance();
    m_result.failure = m_recheck.failure();
    if (m_result.failure.outcome != EDeviceOutcome::success)
    {
        finish(m_result.failure.outcome);
        return true;
    }
    const SSurfaceBinding binding = m_window.binding();
    const SSurfaceEvidence& evidence = m_recheck.evidence();
    if (!m_window.ready() || (binding.provider != evidence.binding.provider) || (binding.window != evidence.binding.window) ||
        (binding.surface != evidence.binding.surface))
    {
        finish(EDeviceOutcome::surface_lost);
        return true;
    }
    if (binding.revision != evidence.binding.revision)
    {
        m_result.failure.operation = "surface observation changed during recheck";
        finish(EDeviceOutcome::unresolved);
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
    m_recheck = {};
    complete = true;
    return true;
}

bool CDeviceOwner::progress(bool& continuation) noexcept
{
    if (m_dependency && !m_window.progress(m_communication, *m_dependency, continuation))
    {
        return false;
    }
    if (m_committed || m_closed || m_instance_drain || m_window.closing()) m_session.close();
    if (!m_session.progress(continuation)) return false;
    if (!m_compute.progress(continuation)) return false;
    if (m_window.closing() && m_device.live() && (m_device.access().enabled.purposes & k_purpose_presentation) &&
        !m_independent_admission)
    {
        m_window_drain = true;
    }
    if ((m_operation == EControl::ensure) && !m_committed && (m_phase != EPhase::idle) &&
        (m_phase != EPhase::result) && device_draining())
    {
        finish(EDeviceOutcome::cancelled);
        continuation = true;
    }
    if (m_window.pending() && m_window.closing() && (m_request.purposes & k_purpose_presentation) &&
        (m_phase != EPhase::idle) && (m_phase != EPhase::result))
    {
        if (m_committed) m_cancelled = true;
        else finish(EDeviceOutcome::surface_lost);
    }
    if (m_cancelled && !m_committed && (m_phase != EPhase::idle) && (m_phase != EPhase::result))
    {
        finish(EDeviceOutcome::cancelled);
        continuation = true;
    }
    switch (m_phase)
    {
        case EPhase::pin:
        {
            const EDeviceOutcome outcome = m_owner.request_selection(m_request.instance, m_request.owner, m_request.capture);
            if (outcome != EDeviceOutcome::success) finish(outcome);
            else m_phase = EPhase::pin_wait;
            continuation = true;
            break;
        }
        case EPhase::pin_wait:
        {
            if (m_owner.selection())
            {
                m_phase = (m_request.purposes & k_purpose_presentation) ? EPhase::window : EPhase::select;
                continuation = true;
            }
            else if (!m_owner.selection_pending()) finish(m_owner.selection_outcome());
            break;
        }
        case EPhase::window:
        {
            if (!m_owner.selection())
            {
                finish(EDeviceOutcome::cancelled);
                break;
            }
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
            const SAccess& access = modules::TExecutionInstance<CInstance>::get(m_owner.m_active)->access();
            const EDeviceOutcome outcome = m_window.create_surface(access, m_owner.m_generation);
            if (outcome != EDeviceOutcome::success)
            {
                m_result.failure.native = m_window.native_result();
                m_result.failure.has_native = outcome == EDeviceOutcome::creation_failed;
                m_result.failure.operation = "vkCreateWin32SurfaceKHR";
                finish(outcome);
            }
            else m_phase = EPhase::select;
            continuation = true;
            break;
        }
        case EPhase::select:
        {
            if (!m_owner.selection())
            {
                finish(EDeviceOutcome::cancelled);
                break;
            }
            if (!m_selection.reading())
            {
                const SAccess& access = modules::TExecutionInstance<CInstance>::get(m_owner.m_active)->access();
                if (!m_selection.begin(access, *m_owner.selection(), m_request, m_window.surface(), m_window.snapshot(), m_window.binding()))
                {
                    finish(EDeviceOutcome::invalid_request);
                    break;
                }
            }
            if (!m_selection.finished() && !m_selection.advance())
            {
                return false;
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
                m_selection.stop_reads();
                m_owner.return_selection();
                if (m_result.failure.outcome != EDeviceOutcome::success) finish(m_result.failure.outcome);
                else if (m_request.purposes & k_purpose_presentation)
                {
                    if (begin_recheck()) m_phase = EPhase::preflight_query;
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
            if (m_owner.selection_pending()) break;
            if ((m_operation == EControl::ensure) && m_device.live())
            {
                const bool sufficient = (m_device.plan().physical == m_plan.physical) &&
                    enabled_device_satisfies(m_device.access().enabled, m_plan.enabled);
                if (sufficient)
                {
                    m_independent_admission |= !(m_request.purposes & k_purpose_presentation) ||
                        (m_request.purposes & k_purpose_compute);
                }
                finish(sufficient ? EDeviceOutcome::success : EDeviceOutcome::device_transition_required);
            }
            else if (m_next_generation == UINT64_MAX) finish(EDeviceOutcome::exhausted);
            else
            {
                m_committed = true;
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
            else if ((m_request.purposes & k_purpose_presentation) && (!m_window.ready() || !m_window.surface()))
            {
                finish(EDeviceOutcome::surface_lost);
            }
            else
            {
                const SAccess& access = modules::TExecutionInstance<CInstance>::get(m_owner.m_active)->access();
                const EDeviceOutcome outcome = m_device.create(access, m_plan, ++m_next_generation);
                const std::uint32_t calls = m_result.failure.calls;
                m_result.failure = m_device.failure();
                m_result.failure.calls = calls;
                if (outcome != EDeviceOutcome::success) finish(outcome);
                else m_phase = EPhase::created;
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
                m_window_drain = false;
                m_independent_admission = !(m_request.purposes & k_purpose_presentation) ||
                    (m_request.purposes & k_purpose_compute);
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
    if ((m_closed || m_instance_drain || m_window_drain) && (m_grant_slot < 0) && !m_pipelines.unresolved_children() &&
        !m_session.native_pending() && !m_compute.native_pending() && m_device.live() &&
        ((m_phase == EPhase::idle) || (m_phase == EPhase::result)))
    {
        if (!retire_device()) return false;
        continuation = true;
    }
    const bool surface_independent = !m_device.live() || m_independent_admission;
    if (m_window.closing() && surface_independent && !m_session.native_pending() && m_window.surface())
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
    if (m_closed || m_committed || m_instance_drain || m_window_drain) outcome = EDeviceOutcome::cancelled;
    else if (m_pipelines.unresolved_children()) outcome = EDeviceOutcome::busy;
    else if (!m_generation || (request.generation != m_generation) || (request.instance != m_device.access().instance)) outcome = EDeviceOutcome::stale;
    else if (m_next_grant == UINT64_MAX) outcome = EDeviceOutcome::exhausted;
    else
    {
        m_grant = ++m_next_grant;
        m_grant_reply.grant = m_grant;
        m_grant_reply.descriptor = &m_device.access();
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
        !message.descriptor || (message.descriptor_size != sizeof(SDeviceRequest)))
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
    const auto* const request = static_cast<const SDeviceRequest*>(message.descriptor);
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
    return begin(message.control, *request);
}

bool CDeviceOwner::service(const modules::CCommunication& communication, const connections::SToken token, CPlatformDependency& dependency) noexcept
{
    if (!service_execution_gate(communication, token))
    {
        return false;
    }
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
    if ((m_phase == EPhase::result) && !m_result_exposed && (m_control_slot >= 0))
    {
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
    if (m_grant_exposed && (m_closed || m_committed || m_instance_drain || m_window_drain) && !m_grant_closing)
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
    return std::min(std::min(m_window.next_wake(), m_session.next_wake()), m_compute.next_wake());
}

bool CDeviceOwner::reserve_workload(const EPipelineKind kind) noexcept
{
    if (m_workload_reserved || m_closed || m_lost || m_instance_drain || device_draining())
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

bool CDeviceOwner::execution_gate(const threading::CErasedPodMsg& pod) noexcept
{
    SExecutionGate gate;
    const std::int32_t slot = pod.query_async_slot();
    if (m_lost || (slot < 0) || !pod.copy_payload_to(gate) || !gate.valid() ||
        (gate.kind != EExecutionGate::close))
    {
        return false;
    }
    if (((slot == m_gate_slot) && m_gate_pending && !std::memcmp(&gate, &m_gate, sizeof(gate))) ||
        ((slot == m_last_gate_slot) && !std::memcmp(&gate, &m_last_gate, sizeof(gate))))
    {
        return true;
    }
    if (m_gate_pending || (slot <= m_last_gate_slot) || (gate.effect_epoch <= m_barrier_serial) ||
        !m_device.live() || (gate.instance != m_device.access().instance) ||
        (gate.device != m_generation))
    {
        return false;
    }
    m_gate = gate;
    m_gate_slot = slot;
    m_gate_pending = true;
    m_barrier_serial = gate.effect_epoch;
    if (gate.scope & k_execution_graphics) m_session.inhibit(gate.effect_epoch, gate.reason);
    if (gate.scope & k_execution_compute) m_compute.inhibit(gate.effect_epoch, gate.reason);
    return true;
}

bool CDeviceOwner::service_execution_gate(const modules::CCommunication& communication,
    const connections::SToken token) noexcept
{
    if (!m_gate_pending || m_lost)
    {
        return true;
    }
    SExecutionGate reply = m_gate;
    reply.kind = EExecutionGate::closed;
    const modules::ESubmission sent = communication.submit(
        { modules::SDestination::EKind::connection, {}, token }, threading::make_pod_message(m_gate_slot, reply));
    if (modules::accepted(sent))
    {
        m_gate_pending = false;
        m_last_gate = m_gate;
        m_last_gate_slot = m_gate_slot;
    }
    return (sent == modules::ESubmission::accepted) || (sent == modules::ESubmission::busy);
}

}   //  namespace rendering::vulkan
