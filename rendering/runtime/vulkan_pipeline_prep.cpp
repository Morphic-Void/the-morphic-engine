
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_pipeline_prep.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    09 Dec 26
//
//  Sequential retained jobs and exact pipeline exposure/cleanup on RenderPrep.

#include "framework/system/system_ids.hpp"
#include <local_type_ids.hpp>
#include "runtime/vulkan_peer.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include <cstring>
#include <new>

namespace rendering::vulkan
{

void CPipelinePrep::SStage::execute(void* const object) noexcept
{
    SStage& job = *static_cast<SStage*>(object);
    if (!job.compile.run()) return;
    SPipelinePhysical original, derived;
    job.outcome = check_pipeline_physical(job.compile.report.compilation, job.compile.report.reflection, original, job.diagnostic);
    if (job.outcome != EPipelineArtifact::success) return;
    job.outcome = derive_pipeline_runtime(job.compile.report.compilation, job.runtime, job.derivation, job.diagnostic);
    if (job.outcome != EPipelineArtifact::success) return;
    shader_reflection::SLimits limits;
    limits.artifact_bytes = k_pipeline_artifact_bytes;
    const shader_reflection::EStatus reflected = job.reflect.run({ &job.runtime,
        CStringView{ (job.runtime.stage == shader::EStage::compute) ? "stage1c1-runtime" : "stage1b2-runtime" } },
        limits, job.reflection);
    if (reflected != shader_reflection::EStatus::success)
    {
        job.outcome = (reflected == shader_reflection::EStatus::limit_exceeded) ? EPipelineArtifact::limit :
            ((reflected == shader_reflection::EStatus::allocation_failed) ? EPipelineArtifact::allocation_failed : EPipelineArtifact::reflection_failed);
        job.diagnostic = {};
        job.diagnostic.outcome = job.outcome;
        job.diagnostic.stage = static_cast<std::uint32_t>(job.runtime.stage);
        job.diagnostic.expected = static_cast<std::uint32_t>(shader_reflection::EStatus::success);
        job.diagnostic.actual = static_cast<std::uint32_t>(reflected);
        return;
    }
    job.outcome = check_pipeline_physical(job.runtime, job.reflection, derived, job.diagnostic);
    if ((job.outcome == EPipelineArtifact::success) && !(original == derived))
    {
        job.outcome = job.diagnostic.outcome = EPipelineArtifact::physical_mismatch;
    }
}

EPipelineOutcome CPipelinePrep::prepare(const std::uint64_t correlation, const SDeviceRequest& request,
    CBakedDocumentBlock&& sources, const EPipelineKind kind) noexcept
{
    if (m_closed || m_lost)
    {
        return EPipelineOutcome::closing;
    }
    if (m_epoch_exhausted)
    {
        return EPipelineOutcome::exhausted;
    }
    if ((m_phase != EPhase::idle) || m_effect_pending || m_prep.compute().pending() ||
        (m_scope == EScope::cleaning) ||
        (m_scope == EScope::clean_wait) || ((m_scope == EScope::done) &&
        (m_prep.m_devices.m_access_phase != CDevicePrep::EAccessPhase::idle)))
    {
        return EPipelineOutcome::busy;
    }
    if (!m_batch || !correlation || (correlation <= m_last_correlation) || !request.valid() ||
        (kind > EPipelineKind::compute_u32) ||
        ((kind == EPipelineKind::graphics_triangle) && !(device_purposes(request.purposes) & k_purpose_graphics)) ||
        ((kind == EPipelineKind::compute_u32) && (request.purposes != k_purpose_compute)) || !sources.is_ready())
    {
        return EPipelineOutcome::invalid_request;
    }
    if (m_inhibit && (request.selection == EDeviceSelection::current))
    {
        return EPipelineOutcome::stale;
    }
    std::uint32_t slot{};
    while ((slot < 2u) && m_records[slot].occupied) ++slot;
    if (slot == 2u) return EPipelineOutcome::busy;
    const std::int64_t required_slots = ((m_scope == EScope::idle) || (m_scope == EScope::done)) ? 2 : 1;
    if ((m_next_slot > (static_cast<std::int64_t>(INT32_MAX) - required_slots + 1)) || (m_next_resource == UINT64_MAX))
    {
        return EPipelineOutcome::exhausted;
    }
    bundle::CBundleView view;
    const CByteConstView bytes = sources.buffer_bytes().const_view();
    if (!view.reset(bytes.data(), bytes.size()).succeeded())
    {
        return EPipelineOutcome::invalid_request;
    }
    m_active = slot;
    m_last_correlation = correlation;
    m_sources = std::move(sources);
    m_bundle = view;
    m_request = request;
    m_cancelled = false;
    m_stage = 0u;
    m_result = {};
    m_result.kind = kind;
    m_result.correlation = correlation;
    m_result.epoch = (kind == EPipelineKind::compute_u32) ? m_compute_epoch : m_epoch;
    SRecord& record = m_records[slot];
    record = {};
    record.occupied = true;
    record.descriptor.link = m_prep.m_link;
    record.descriptor.correlation = correlation;
    record.descriptor.resource = ++m_next_resource;
    record.descriptor.epoch = (kind == EPipelineKind::compute_u32) ? m_compute_epoch : m_epoch;
    record.descriptor.kind = kind;
    record.descriptor.stage_count = (kind == EPipelineKind::compute_u32) ? 1u : 2u;
    record.descriptor.presentation = (kind == EPipelineKind::graphics_triangle) &&
        ((request.purposes & k_purpose_presentation) != 0u);
    if (kind == EPipelineKind::compute_u32)
    {
        std::memset(&record.descriptor.recipe, 0, sizeof(record.descriptor.recipe));
    }
    std::uint64_t hash = 14695981039346656037ull;
    for (std::size_t i = 0u; i < bytes.size(); ++i) hash = (hash ^ bytes.data()[i]) * 1099511628211ull;
    record.descriptor.source_hash = hash;
    m_result.resource = record.descriptor.resource;
    m_phase = EPhase::ensure;
    return EPipelineOutcome::success;
}

void CPipelinePrep::finish(const EPipelineOutcome outcome) noexcept
{
    m_result.outcome = outcome;
    m_phase = EPhase::finish;
    if (outcome != EPipelineOutcome::success) m_records[m_active].closing = true;
}

bool CPipelinePrep::cancel(const std::uint64_t correlation) noexcept
{
    if ((m_phase == EPhase::idle) || (m_phase == EPhase::result) || (correlation != m_last_correlation) || m_cancelled)
    {
        return false;
    }
    m_cancelled = true;
    if (m_scope == EScope::send)
    {
        // Nothing escaped: cancellation needs no new child-open admission.
        m_scope = EScope::done;
        m_prep.m_devices.m_child_hold = false;
        m_prep.m_devices.return_access();
    }
    if (m_phase == EPhase::ensuring) (void)m_prep.m_devices.cancel();
    m_records[m_active].closing = true;
    return true;
}

EPipelineOutcome CPipelinePrep::withdraw(const std::uint64_t resource, const bool invalidation) noexcept
{
    for (SRecord& record : m_records)
    {
        if (record.occupied && (record.descriptor.resource == resource))
        {
            record.closing = true;
            record.invalidation |= invalidation;
            return EPipelineOutcome::success;
        }
    }
    return EPipelineOutcome::not_pending;
}

bool CPipelinePrep::take_result(SPipelineResult& result) noexcept
{
    if (m_phase != EPhase::result) return false;
    result = std::move(m_result);
    m_result = {};
    m_sources = {};
    m_bundle.clear();
    m_compile = {};
    m_phase = EPhase::idle;
    return true;
}

void CPipelinePrep::close() noexcept
{
    m_closed = true;
    (void)cancel(m_last_correlation);
    for (SRecord& record : m_records) record.closing = true;
}

void CPipelinePrep::lost() noexcept
{
    m_lost = true;
    close();
    if ((m_scope != EScope::idle) && (m_scope != EScope::done))
    {
        m_scope = EScope::lost;
    }
}

bool CPipelinePrep::pending() const noexcept
{
    if ((m_phase != EPhase::idle) || m_queued || m_effect_pending || m_buffer_obligation ||
        ((m_scope != EScope::idle) && (m_scope != EScope::done)))
    {
        return true;
    }
    for (const SRecord& record : m_records)
    {
        if (record.occupied) return true;
    }
    return false;
}

const SPipelineDescriptor* CPipelinePrep::hold_compute(const std::uint64_t resource) noexcept
{
    if (m_closed || m_lost || m_buffer_obligation || (m_scope != EScope::open) ||
        ((m_phase != EPhase::idle) && (m_phase != EPhase::result)))
    {
        return nullptr;
    }
    for (SRecord& record : m_records)
    {
        if (record.occupied && record.accepted && !record.closing && !record.destroyed &&
            !record.local_compute_pin && (record.descriptor.kind == EPipelineKind::compute_u32) &&
            (record.descriptor.resource == resource))
        {
            record.local_compute_pin = true;
            m_buffer_obligation = true;
            return &record.descriptor;
        }
    }
    return nullptr;
}

void CPipelinePrep::release_compute(const std::uint64_t resource) noexcept
{
    if (!m_buffer_obligation) return;
    for (SRecord& record : m_records)
    {
        if (record.local_compute_pin && (record.descriptor.resource == resource))
        {
            record.local_compute_pin = false;
            m_buffer_obligation = false;
            return;
        }
    }
}

bool CPipelinePrep::compute_available(const std::uint64_t resource) const noexcept
{
    if (m_closed || m_lost || (m_scope != EScope::open))
    {
        return false;
    }
    for (const SRecord& record : m_records)
    {
        if (record.local_compute_pin && record.accepted && !record.closing && !record.destroyed &&
            (record.descriptor.resource == resource))
        {
            return true;
        }
    }
    return false;
}

SPipelineStatus CPipelinePrep::status() const noexcept
{
    SPipelineStatus value;
    value.correlation = m_last_correlation;
    value.epoch = m_epoch;
    value.operation_pending = m_phase != EPhase::idle;
    value.result_ready = m_phase == EPhase::result;
    value.job_pending = m_queued;
    value.child_pending = (m_scope != EScope::idle) && (m_scope != EScope::done);
    value.effects_pending = m_effect_pending;
    value.fresh_check_required = m_inhibit;
    for (std::uint32_t i = 0u; i < 2u; ++i)
    {
        const SRecord& record = m_records[i];
        if (!record.occupied) continue;
        value.resources[i] = record.descriptor.resource;
        if (record.accepted && !record.closing)
        {
            value.current[static_cast<std::uint32_t>(record.descriptor.kind)] = record.descriptor.resource;
        }
        ++value.occupied;
        value.exposed += record.exposed;
        value.accepted += record.accepted;
        value.closing += record.closing;
        value.returned += record.returned;
    }
    return value;
}

bool CPipelinePrep::facts() noexcept
{
    const SSelectionView* view{};
    const SDeviceResult::SIdentity& selected = m_device_result.selected;
    const EDeviceOutcome outcome = m_prep.m_audit.pin_selection(m_prep.m_link, m_device_result.instance,
        selected.owner, selected.capture, view);
    if (outcome == EDeviceOutcome::busy) return true;
    if ((outcome != EDeviceOutcome::success) || !view)
    {
        finish(EPipelineOutcome::stale);
        return true;
    }
    bool valid = (view->owner == selected.owner) && (view->capture == selected.capture) &&
        (view->instance == m_device_result.instance) && view->facts;
    const SAuditDevice* device{};
    if (valid)
    {
        for (std::size_t i = 0u; i < view->facts->devices.size(); ++i)
        {
            const SAuditDevice& candidate = view->facts->devices[i];
            if (candidate.id == selected.local) device = &candidate;
        }
    }
    SPipelineDescriptor& descriptor = m_records[m_active].descriptor;
    const std::uint32_t purpose = (descriptor.kind == EPipelineKind::compute_u32) ? k_purpose_compute : k_purpose_graphics;
    valid = valid && device &&
        (std::memcmp(device->identity.deviceUUID, selected.uuid, VK_UUID_SIZE) == 0) &&
        (device_eligibility(*view->facts, *device, purpose).status == EEligibility::eligible);
    if (valid && (descriptor.kind == EPipelineKind::graphics_triangle))
    {
        const SAuditFacts& facts = *view->facts;
        valid = (device->format_first <= facts.formats.size()) &&
            (device->format_count <= (facts.formats.size() - device->format_first));
        bool found{};
        for (const VkFormat format : { VK_FORMAT_B8G8R8A8_SRGB, VK_FORMAT_R8G8B8A8_SRGB,
            VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM })
        {
            if (!valid || found)
            {
                break;
            }
            if (descriptor.presentation && (format != m_device_result.configuration.format.format))
            {
                continue;
            }
            for (std::uint32_t i = 0u; i < device->format_count; ++i)
            {
                const SAuditFormat& fact = facts.formats[device->format_first + i];
                if ((fact.device == device->id) && (fact.format == format) &&
                    (fact.value.optimalTilingFeatures & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT))
                {
                    descriptor.recipe.colour = format;
                    found = true;
                }
            }
        }
        valid &= found;
    }
    const bool returned = m_prep.m_audit.return_selection(m_prep.m_link, selected.capture, m_device_result.instance);
    if (!returned) return false;
    if (!valid)
    {
        finish(EPipelineOutcome::physical_mismatch);
        return true;
    }
    descriptor.instance = m_device_result.instance;
    descriptor.device = m_device_result.generation;
    descriptor.selected = selected;
    MV_LOG(info, "Vulkan pipeline recipe resource {} version {} format {} presentation {} source {} owner {} capture {} local {}",
        descriptor.resource, descriptor.recipe.version, static_cast<unsigned>(descriptor.recipe.colour), descriptor.presentation,
        descriptor.source_hash, selected.owner, selected.capture, selected.local);
    m_records[m_active].checked_epoch = descriptor.epoch;
    if (descriptor.presentation)
    {
        descriptor.surface = { m_device_result.provider, m_device_result.window, m_device_result.surface, m_device_result.observation };
        if (!descriptor.surface.provider || !descriptor.surface.window || !descriptor.surface.surface || !descriptor.surface.revision)
        {
            finish(EPipelineOutcome::stale);
            return true;
        }
    }
    m_phase = EPhase::access;
    return true;
}

bool CPipelinePrep::reserve_stage() noexcept
{
    if (!m_compile.entries.count())
    {
        const bool compute = m_records[m_active].descriptor.kind == EPipelineKind::compute_u32;
        const std::uint32_t count = compute ? 1u : 2u;
        if (!m_compile.entries.initialise(count))
        {
            return false;
        }
        for (std::uint32_t i = 0u; i < count; ++i)
        {
            shader::SEntry& entry = m_compile.entries[i];
            if (!entry.source_path.set(compute ? "compute_u32.hlsl" : "triangle.hlsl") ||
                !entry.entry_point.set(compute ? "compute_u32" : (i ? "triangle_ps" : "triangle_vs")))
            {
                return false;
            }
            entry.stage = compute ? shader::EStage::compute : (i ? shader::EStage::pixel : shader::EStage::vertex);
            entry.options.optimisation = shader::EOptimisation::level_3;
            entry.options.debug = shader::EDebug::none;
            entry.options.warnings_as_errors = true;
        }
    }
    if (!m_job_storage.resize(sizeof(SStage), alignof(SStage)))
    {
        return false;
    }
    m_job = ::new (static_cast<void*>(m_job_storage.data())) SStage;
    shader_compiler::SLimits compile;
    shader_reflection::SLimits reflection;
    compile.artifact_bytes = reflection.artifact_bytes = k_pipeline_artifact_bytes;
    // Two compiler and two original-reflection reports share the 64 KiB cap.
    compile.diagnostic_bytes = reflection.diagnostic_bytes = 16384u;
    const shader_conditioning::EPreparation prepared = m_job->compile.prepare(m_compile, m_stage, m_bundle,
        CStringView{ (m_records[m_active].descriptor.kind == EPipelineKind::compute_u32) ?
            "stage1c1-compute" : "stage1b2-triangle" }, compile, reflection);
    return (prepared == shader_conditioning::EPreparation::ready) && m_job->reflect.prepare();
}

bool CPipelinePrep::submit(const threading::FBatchWork function, void* const object) noexcept
{
    // Route zero is armed before submit, which can invoke the callback inline.
    const EPhase phase = m_phase;
    const std::uint32_t stage = m_stage;
    m_queued = true;
    m_result.submission = m_batch->submit(function, object, 0u);
    MV_LOG(info, "Vulkan pipeline batch resource {} phase {} stage {} submission {}", m_result.resource,
        static_cast<unsigned>(phase), stage, static_cast<unsigned>(m_result.submission.status));
    if (m_result.submission.status == threading::EBatchSubmission::queued)
    {
        return true;
    }
    m_queued = false;
    if (m_result.submission.status == threading::EBatchSubmission::completed_inline) collect(threading::EBatchCompletion::executed);
    else finish(EPipelineOutcome::batch_rejected);
    return true;
}

bool CPipelinePrep::complete(const threading::SBatchResponse response) noexcept
{
    if (response.correlation || !m_queued)
    {
        return false;
    }
    m_queued = false;
    collect(response.completion);
    return true;
}

void CPipelinePrep::collect(const threading::EBatchCompletion completion) noexcept
{
    m_result.completion = completion;
    MV_LOG(info, "Vulkan pipeline completion resource {} phase {} stage {} outcome {}", m_result.resource,
        static_cast<unsigned>(m_phase), m_stage, static_cast<unsigned>(completion));
    if (completion != threading::EBatchCompletion::executed)
    {
        finish(EPipelineOutcome::batch_discarded);
        return;
    }
    SRecord& record = m_records[m_active];
    if (m_phase == EPhase::stages)
    {
        const EPipelineArtifact outcome = m_job->outcome;
        m_result.artifact = m_job->diagnostic;
        m_result.derivation[m_stage] = m_job->derivation;
        record.descriptor.stages[m_stage] = m_job->derivation;
        m_result.original[m_stage] = std::move(m_job->compile.report);
        m_result.runtime[m_stage] = std::move(m_job->runtime);
        m_job->~SStage();
        m_job = nullptr;
        m_job_storage = {};
        if (m_result.original[m_stage].compilation.status != shader::EStatus::success) finish(EPipelineOutcome::compilation_failed);
        else if (m_result.original[m_stage].reflection.status() != shader_reflection::EStatus::success) finish(EPipelineOutcome::reflection_failed);
        else if (outcome == EPipelineArtifact::reflection_failed) finish(EPipelineOutcome::reflection_failed);
        else if (outcome == EPipelineArtifact::unsupported) finish(EPipelineOutcome::unsupported);
        else if (outcome != EPipelineArtifact::success)
        {
            finish((outcome == EPipelineArtifact::limit) ? EPipelineOutcome::limit :
                ((outcome == EPipelineArtifact::allocation_failed) ? EPipelineOutcome::allocation_failed : EPipelineOutcome::physical_mismatch));
        }
        else if (++m_stage == record.descriptor.stage_count) m_phase = EPhase::native;
    }
    else if (m_phase == EPhase::native)
    {
        m_result.native = record.native.result;
        m_result.created = record.native.result.outcome == EPipelineNative::success;
        // Lost peer: collect CPU results, retain all native backing for escalation.
        if (m_lost)
        {
            finish(EPipelineOutcome::cleanup_pending);
            return;
        }
        record.native.destroy_modules();
        MV_LOG(info, "Vulkan pipeline modules released resource {} native {} calls {}", record.descriptor.resource,
            static_cast<unsigned>(record.native.result.outcome), record.native.result.calls);
        if (!m_result.created) finish(EPipelineOutcome::native_failed);
        else
        {
            record.descriptor.pipeline = record.native.handles.pipeline;
            record.descriptor.layout = record.native.handles.layout;
            record.descriptor.render_pass = record.native.handles.render_pass;
            record.descriptor.descriptor_set_layout = record.native.handles.descriptor_set_layout;
            m_phase = EPhase::offering;
        }
    }
    if (m_cancelled || m_closed) finish(EPipelineOutcome::cancelled);
    else if (record.superseded) finish(EPipelineOutcome::superseded);
}

bool CPipelinePrep::cleanup() noexcept
{
    if (m_queued || m_lost)
    {
        return true;
    }
    if ((m_phase == EPhase::finish) && m_job)
    {
        m_job->~SStage();
        m_job = nullptr;
        m_job_storage = {};
    }
    bool any{};
    for (SRecord& record : m_records)
    {
        if (!record.occupied) continue;
        if (!record.local_compute_pin && (record.closing || record.rejected || record.returned) &&
            (!record.exposed || record.rejected || record.returned))
        {
            if (!record.destroyed)
            {
                record.native.destroy();
                MV_LOG(info, "Vulkan pipeline destroyed resource {} instance {} device {}", record.descriptor.resource,
                    record.descriptor.instance, record.descriptor.device);
            }
            record.destroyed = true;
            if (!record.exposed) record = {};
        }
        any |= record.occupied;
    }
    if (!any && !m_buffer_obligation &&
        ((m_phase == EPhase::idle) || (m_phase == EPhase::result) || (m_phase == EPhase::finish)) &&
        (m_scope == EScope::open)) m_scope = EScope::cleaning;
    if (!any && !m_buffer_obligation && (m_scope == EScope::send))
    {
        m_scope = EScope::done;
        m_prep.m_devices.m_child_hold = false;
        m_prep.m_devices.return_access();
    }
    if (!any && (m_phase == EPhase::finish) && (m_scope == EScope::idle))
    {
        // Cancellation can precede a pending access grant and child_open. Keep
        // servicing its return, including late grant delivery, before terminal.
        m_prep.m_devices.return_access();
    }
    return true;
}

bool CPipelinePrep::progress(bool& continuation) noexcept
{
    if (m_queued) return true;
    if (m_lost) return true;
    CDevicePrep& device = m_prep.m_devices;
    if (device.m_returning && (m_scope != EScope::idle) && (m_scope != EScope::done))
    {
        (void)cancel(m_last_correlation);
        for (SRecord& record : m_records) record.closing = true;
    }
    const EPhase previous_phase = m_phase;
    const std::uint32_t previous_stage = m_stage;
    if ((m_phase != EPhase::idle) && (m_phase != EPhase::result) && (m_phase != EPhase::finish) &&
        (m_phase != EPhase::ensuring) && (m_cancelled || m_closed || m_records[m_active].superseded))
    {
        finish(m_records[m_active].superseded ? EPipelineOutcome::superseded : EPipelineOutcome::cancelled);
    }
    switch (m_phase)
    {
        case EPhase::ensure:
        {
            const EDeviceOutcome outcome = device.control(EControl::ensure, m_request);
            if (outcome == EDeviceOutcome::success) m_phase = EPhase::ensuring;
            else finish((outcome == EDeviceOutcome::busy) ? EPipelineOutcome::busy : EPipelineOutcome::stale);
            break;
        }
        case EPhase::ensuring:
        {
            if (!device.take_result(m_device_result)) break;
            m_result.device = m_device_result.failure;
            if (m_cancelled || m_closed) finish(EPipelineOutcome::cancelled);
            else if (m_device_result.failure.outcome != EDeviceOutcome::success) finish(EPipelineOutcome::stale);
            else m_phase = EPhase::facts;
            break;
        }
        case EPhase::facts:
        {
            if (!facts()) return false;
            break;
        }
        case EPhase::access:
        {
            if (device.m_view && !device.m_returning && (device.m_instance == m_device_result.instance) &&
                (device.m_generation == m_device_result.generation)) m_phase = EPhase::acquiring;
            else
            {
                const EDeviceOutcome outcome = device.request_access(m_device_result.instance, m_device_result.generation);
                if (outcome == EDeviceOutcome::success) m_phase = EPhase::acquiring;
                else finish((outcome == EDeviceOutcome::busy) ? EPipelineOutcome::busy : EPipelineOutcome::stale);
            }
            break;
        }
        case EPhase::acquiring:
        {
            if (!device.m_view)
            {
                if (device.m_access_phase == CDevicePrep::EAccessPhase::idle) finish(EPipelineOutcome::stale);
                break;
            }
            if (device.m_returning || (device.m_instance != m_device_result.instance) || (device.m_generation != m_device_result.generation))
            {
                finish(EPipelineOutcome::stale);
                break;
            }
            m_access = *device.m_view;
            m_records[m_active].descriptor.device_grant = device.m_grant;
            if ((m_scope == EScope::idle) || (m_scope == EScope::done))
            {
                if (m_next_slot > INT32_MAX)
                {
                    finish(EPipelineOutcome::exhausted);
                    break;
                }
                m_scope_slot = static_cast<std::int32_t>(m_next_slot++);
                m_child = {};
                m_child.instance = device.m_instance;
                m_child.device = device.m_generation;
                m_child.identity = device.m_grant;
                device.m_child_hold = true;
                m_scope = EScope::send;
            }
            m_records[m_active].slot = static_cast<std::int32_t>(m_next_slot++);
            m_phase = EPhase::child;
            break;
        }
        case EPhase::child:
        {
            if (m_scope == EScope::open) m_phase = EPhase::stages;
            break;
        }
        case EPhase::stages:
        {
            if (!reserve_stage()) finish(EPipelineOutcome::allocation_failed);
            else if (!submit(&SStage::execute, m_job))
            {
                return false;
            }
            break;
        }
        case EPhase::native:
        {
            SRecord& record = m_records[m_active];
            if ((m_scope != EScope::open) || device.m_returning) finish(EPipelineOutcome::closing);
            else if (!(record.descriptor.kind == EPipelineKind::compute_u32 ?
                record.native.prepare_compute(m_access, m_result.runtime[0].shader.view()) :
                record.native.prepare(m_access, record.descriptor.recipe,
                    m_result.runtime[0].shader.view(), m_result.runtime[1].shader.view())))
            {
                m_result.native = record.native.result;
                finish((record.native.result.outcome == EPipelineNative::missing_entry) ? EPipelineOutcome::missing_entry : EPipelineOutcome::invalid_request);
            }
            else if (!submit(&CPipelineNativeJob::execute, &record.native))
            {
                return false;
            }
            break;
        }
        case EPhase::offering:
        {
            break;
        }
        case EPhase::finish:
        {
            if (!cleanup()) return false;
            const SRecord& record = m_records[m_active];
            bool other_resource{};
            for (const SRecord& other : m_records)
            {
                other_resource |= (&other != &record) && other.occupied;
            }
            const bool scope_settled = other_resource || (((m_scope == EScope::idle) || (m_scope == EScope::done)) &&
                (device.m_access_phase == CDevicePrep::EAccessPhase::idle));
            if ((m_result.outcome == EPipelineOutcome::success) || (!record.occupied && scope_settled))
            {
                m_result.cleanup_complete = !record.occupied;
                m_phase = EPhase::result;
            }
            break;
        }
        case EPhase::idle:
        case EPhase::result:
        {
            break;
        }
    }
    if (!cleanup()) return false;
    if (m_closed && (m_phase == EPhase::result))
    {
        SPipelineResult discarded;
        (void)take_result(discarded);
    }
    continuation |= (previous_phase != m_phase) || (previous_stage != m_stage);
    return true;
}

bool CPipelinePrep::receive(const threading::CErasedPodMsg& pod) noexcept
{
    SPipelineMessage message;
    const std::int32_t slot = pod.query_async_slot();
    if (m_lost || (slot < 0) || !pod.copy_payload_to(message) || !message.valid())
    {
        return false;
    }
    if ((message.kind == EPipelineMessage::child_opened) || (message.kind == EPipelineMessage::child_cleaned))
    {
        if ((slot != m_scope_slot) || (message.instance != m_child.instance) || (message.device != m_child.device) ||
            (message.identity != m_child.identity))
        {
            return false;
        }
        if (message.kind == EPipelineMessage::child_opened)
        {
            if (m_scope != EScope::waiting) return false;
            if (!message.status) m_scope = EScope::open;
            else
            {
                m_scope = EScope::done;
                m_prep.m_devices.m_child_hold = false;
                m_prep.m_devices.return_access();
                finish(EPipelineOutcome::closing);
            }
        }
        else
        {
            if (m_scope != EScope::clean_wait) return false;
            m_scope = EScope::done;
            m_prep.m_devices.m_child_hold = false;
            m_prep.m_devices.return_access();
        }
        MV_LOG(info, "Vulkan pipeline consumed child kind {} instance {} device {} grant {} status {}", static_cast<unsigned>(message.kind),
            message.instance, message.device, message.identity, message.status);
        return true;
    }
    SRecord* record{};
    for (SRecord& candidate : m_records)
    {
        if (candidate.occupied && (candidate.slot == slot) && (candidate.descriptor.resource == message.identity) &&
            (candidate.descriptor.device == message.device) && (candidate.descriptor.instance == message.instance)) record = &candidate;
    }
    if (!record) return false;
    if (!record->exposed) return false;
    MV_LOG(info, "Vulkan pipeline consumed resource kind {} instance {} device {} resource {}", static_cast<unsigned>(message.kind),
        message.instance, message.device, message.identity);
    if ((message.kind == EPipelineMessage::accepted) || (message.kind == EPipelineMessage::rejected))
    {
        const bool accepted = message.kind == EPipelineMessage::accepted;
        if (record->accepted || record->rejected)
        {
            return record->accepted == accepted;
        }
        record->accepted = accepted;
        record->rejected = !accepted;
        if (!accepted) record->closed = record->returned = true;
        if (record == &m_records[m_active])
        {
            m_result.accepted = accepted;
            finish(m_cancelled ? EPipelineOutcome::cancelled : (record->superseded ?
                EPipelineOutcome::superseded : (accepted ? EPipelineOutcome::success : EPipelineOutcome::rejected)));
        }
        return true;
    }
    if (message.kind == EPipelineMessage::closed)
    {
        if (!record->accepted) return false;
        record->closed = record->closing = true;
        return true;
    }
    if (message.kind == EPipelineMessage::returned)
    {
        if (!record->closed || !record->accepted)
        {
            return false;
        }
        record->returned = true;
        return true;
    }
    return false;
}

bool CPipelinePrep::service(const modules::CCommunication& communication, const connections::SToken token) noexcept
{
    if (m_lost) return true;
    const modules::SDestination destination{ modules::SDestination::EKind::connection, {}, token };
    if ((m_scope == EScope::send) || (m_scope == EScope::cleaning))
    {
        SPipelineMessage message = m_child;
        message.kind = (m_scope == EScope::send) ? EPipelineMessage::child_open : EPipelineMessage::child_clean;
        const modules::ESubmission sent = communication.submit(destination, threading::make_pod_message(m_scope_slot, message));
        if (modules::accepted(sent)) m_scope = (m_scope == EScope::send) ? EScope::waiting : EScope::clean_wait;
        if ((sent != modules::ESubmission::accepted) && (sent != modules::ESubmission::busy))
        {
            return false;
        }
        if (sent == modules::ESubmission::busy) return true;
    }
    for (SRecord& record : m_records)
    {
        if (!record.occupied) continue;
        SPipelineMessage message;
        message.instance = record.descriptor.instance;
        message.device = record.descriptor.device;
        message.identity = record.descriptor.resource;
        if ((&record == &m_records[m_active]) && (m_phase == EPhase::offering) && !record.exposed && !record.closing &&
            (!m_inhibit || (record.checked_epoch ==
                ((record.descriptor.kind == EPipelineKind::compute_u32) ? m_compute_epoch : m_epoch))))
        {
            message.kind = EPipelineMessage::offer;
            message.descriptor = &record.descriptor;
            message.descriptor_size = sizeof(record.descriptor);
        }
        else if (record.exposed && record.closing && !record.withdraw_sent && !record.rejected && !record.returned)
        {
            message.kind = EPipelineMessage::withdraw;
            message.flags = record.invalidation ? 1u : 0u;
        }
        else if (record.exposed && record.destroyed)
        {
            message.kind = EPipelineMessage::retired;
        }
        else continue;
        const modules::ESubmission sent = communication.submit(destination, threading::make_pod_message(record.slot, message));
        if (modules::accepted(sent))
        {
            MV_LOG(info, "Vulkan pipeline published resource kind {} instance {} device {} resource {} epoch {}", static_cast<unsigned>(message.kind),
                message.instance, message.device, message.identity, record.descriptor.epoch);
            if (message.kind == EPipelineMessage::offer) record.exposed = true;
            else if (message.kind == EPipelineMessage::withdraw) record.withdraw_sent = true;
            else record = {};
        }
        if ((sent != modules::ESubmission::accepted) && (sent != modules::ESubmission::busy))
        {
            return false;
        }
        if (sent == modules::ESubmission::busy) return true;
    }
    return true;
}

enum class EPipelineBaselineField : std::uint32_t
{
    none,
#define BASELINE_TYPE(Type)
#define BASELINE_FIELD(Type, Member, Role) Type##_##Member,
#define BASELINE_END()
#include "runtime/vulkan_baseline_fields.def"
#undef BASELINE_TYPE
#undef BASELINE_FIELD
#undef BASELINE_END
};

static bool same_value(const SBaselineComparison& comparison, const SBaselineValue& left,
    const SBaselineValue& right, std::uint32_t& work) noexcept
{
    if (!work || (left.kind != right.kind) || (left.field != right.field) || (left.component != right.component))
    {
        return false;
    }
    --work;
    switch (left.kind)
    {
        case EBaselineValue::unsigned_integer:
        {
            return left.unsigned_value == right.unsigned_value;
        }
        case EBaselineValue::signed_integer:
        {
            return left.signed_value == right.signed_value;
        }
        case EBaselineValue::text:
        {
            if ((left.text_count != right.text_count) || (left.text_first > comparison.text.size()) ||
                (right.text_first > comparison.text.size()) || (left.text_count > (comparison.text.size() - left.text_first)) ||
                (right.text_count > (comparison.text.size() - right.text_first)) || (left.text_count > work))
            {
                return false;
            }
            work -= left.text_count;
            return !left.text_count || !std::memcmp((comparison.text.data() + left.text_first),
                (comparison.text.data() + right.text_first), left.text_count);
        }
        default:
        {
            // Keys for the narrow admitted records are scalar/text. Unknown,
            // aggregate, missing or new key shapes cannot prove this classifier.
            return false;
        }
    }
}

bool pipeline_surface_geometry_only(const SBaselineComparison& comparison) noexcept
{
    if (!comparison.complete || comparison.has_unresolved || comparison.has_unstored_impact ||
        (comparison.impacts.size() != comparison.differences.size()))
    {
        return false;
    }
    using Field = EPipelineBaselineField;
    std::uint32_t work = k_pipeline_schema_visits;
    bool surface{};
    for (std::size_t i = 0u; i < comparison.impacts.size(); ++i)
    {
        if (!work) return false;
        --work;
        const SBaselineImpact& impact = comparison.impacts[i];
        if (impact.reason == EBaselineImpact::informational)
        {
            continue;
        }
        if ((impact.reason != EBaselineImpact::surface_configuration) || (impact.difference != i))
        {
            return false;
        }
        surface = true;
        const SBaselineDifference& difference = comparison.differences[i];
        const Field field = static_cast<Field>(difference.field);
        const bool rectangle = field == Field::PlatformDesktopState_rectangle;
        const bool extent = (field == Field::PlatformSignalState_extent) || (field == Field::PlatformDesktopImageState_path_source_extent);
        const std::uint32_t leaves = rectangle ? 4u : 2u;
        if ((!rectangle && !extent) || (difference.change != EBaselineChange::modified) ||
            (difference.subject != impact.subject) || !difference.previous || !difference.candidate ||
            (difference.previous_count != difference.candidate_count) || (difference.previous_count <= (leaves + 1u)) ||
            (difference.previous_first > comparison.values.size()) || (difference.candidate_first > comparison.values.size()) ||
            (difference.previous_count > (comparison.values.size() - difference.previous_first)) ||
            (difference.candidate_count > (comparison.values.size() - difference.candidate_first)))
        {
            return false;
        }
        const std::uint32_t prefix = difference.previous_count - leaves - 1u;
        for (std::uint32_t j = 0u; j < prefix; ++j)
        {
            if (!same_value(comparison, comparison.values[difference.previous_first + j],
                comparison.values[difference.candidate_first + j], work))
            {
                return false;
            }
        }
        const SBaselineValue& old_shape = comparison.values[difference.previous_first + prefix];
        const SBaselineValue& new_shape = comparison.values[difference.candidate_first + prefix];
        if ((old_shape.kind != EBaselineValue::structure) || (new_shape.kind != EBaselineValue::structure) ||
            (old_shape.field != difference.field) || (new_shape.field != difference.field) || old_shape.component ||
            new_shape.component || old_shape.unsigned_value || new_shape.unsigned_value)
        {
            return false;
        }
        const std::uint32_t first = static_cast<std::uint32_t>(rectangle ? Field::PlatformRect_x : Field::PlatformExtent_width);
        bool changed{};
        for (std::uint32_t j = 0u; j < leaves; ++j)
        {
            if (!work) return false;
            --work;
            const SBaselineValue& old_value = comparison.values[difference.previous_first + prefix + 1u + j];
            const SBaselineValue& new_value = comparison.values[difference.candidate_first + prefix + 1u + j];
            const bool signed_value = rectangle && (j < 2u);
            const EBaselineValue kind = signed_value ? EBaselineValue::signed_integer : EBaselineValue::unsigned_integer;
            if ((old_value.field != (first + j)) || (new_value.field != (first + j)) || old_value.component || new_value.component ||
                (old_value.kind != kind) || (new_value.kind != kind))
            {
                return false;
            }
            if (signed_value)
            {
                if ((old_value.signed_value < INT32_MIN) || (old_value.signed_value > INT32_MAX) ||
                    (new_value.signed_value < INT32_MIN) || (new_value.signed_value > INT32_MAX))
                {
                    return false;
                }
                changed |= old_value.signed_value != new_value.signed_value;
            }
            else
            {
                if ((old_value.unsigned_value > UINT32_MAX) || (new_value.unsigned_value > UINT32_MAX))
                {
                    return false;
                }
                changed |= old_value.unsigned_value != new_value.unsigned_value;
            }
        }
        if (!changed) return false;
    }
    return surface;
}

bool CPipelinePrep::effects(const std::uint64_t correlation, const SBaselineComparison& comparison, bool& complete) noexcept
{
    complete = false;
    if (!correlation || (correlation < m_effect))
    {
        return false;
    }
    if (m_effect != correlation)
    {
        if (m_effect_pending) return false;
        m_effect = correlation;
        m_effect_epoch = 0u;
        m_effect_pending = true;
        m_inhibit |= comparison.has_unresolved;
        bool environment = comparison.invalidate_prior_environment;
        bool attachment{}, surface{}, uncertain = comparison.has_unresolved;
        for (std::size_t i = 0u; i < comparison.impacts.size(); ++i)
        {
            const SBaselineImpact& impact = comparison.impacts[i];
            environment |= impact.reason == EBaselineImpact::invalidate_prior_environment;
            attachment |= impact.reason == EBaselineImpact::attachment_format;
            surface |= impact.reason == EBaselineImpact::surface_configuration;
            uncertain |= impact.reason == EBaselineImpact::new_use_not_authorised;
        }
        if (comparison.has_unstored_impact)
        {
            environment |= comparison.unstored_impact.reason == EBaselineImpact::invalidate_prior_environment;
            attachment |= comparison.unstored_impact.reason == EBaselineImpact::attachment_format;
            surface |= comparison.unstored_impact.reason == EBaselineImpact::surface_configuration;
            uncertain |= comparison.unstored_impact.reason == EBaselineImpact::new_use_not_authorised;
        }
        const bool withdraw_surface = surface && !pipeline_surface_geometry_only(comparison);
        m_inhibit |= uncertain;
        const std::uint32_t scope = ((environment || uncertain) ?
            (k_execution_graphics | k_execution_compute) : 0u) |
            ((attachment || withdraw_surface) ? k_execution_graphics : 0u);
        if (scope)
        {
            // Exhaustion permanently fences new work, but never skips known
            // closure or lets a failed effect report imply successful adoption.
            m_epoch_exhausted |= m_barrier_serial == UINT64_MAX;
            if (!m_epoch_exhausted)
            {
                m_effect_epoch = ++m_barrier_serial;
                if (scope & k_execution_graphics) m_epoch = m_effect_epoch;
                if (scope & k_execution_compute) m_compute_epoch = m_effect_epoch;
            }
        }
        for (std::uint32_t i = 0u; i < 2u; ++i)
        {
            SRecord& record = m_records[i];
            m_effect_resources[i] = 0u;
            const bool graphics = record.descriptor.kind == EPipelineKind::graphics_triangle;
            const bool affected = environment || (graphics && attachment) ||
                (graphics && withdraw_surface && record.descriptor.presentation) ||
                (uncertain && !record.accepted);
            if (record.occupied && affected)
            {
                m_effect_resources[i] = record.descriptor.resource;
                record.closing = record.superseded = true;
                record.invalidation |= environment || (graphics && attachment);
            }
        }
        if (m_effect_epoch)
        {
            std::uint64_t instance{}, device{};
            for (const SRecord& record : m_records)
            {
                if (record.occupied && record.exposed && !record.destroyed)
                {
                    instance = record.descriptor.instance;
                    device = record.descriptor.device;
                }
            }
            if (!m_prep.session().inhibit(m_effect_epoch, scope,
                ((environment || attachment || withdraw_surface) ? EExecutionReason::affected_change :
                    EExecutionReason::uncertainty), instance, device))
            {
                return false;
            }
        }
    }
    if (m_lost)
    {
        m_effect_pending = false;
        return false;
    }
    for (const std::uint64_t resource : m_effect_resources)
    {
        if (!resource) continue;
        for (const SRecord& record : m_records)
        {
            if (record.occupied && (record.descriptor.resource == resource) && record.exposed && !record.closed && !record.rejected)
            {
                return true;
            }
        }
    }
    if (m_effect_epoch && !m_prep.session().effects_complete(m_effect_epoch))
    {
        return true;
    }
    m_effect_pending = false;
    complete = true;
    return !m_epoch_exhausted;
}

}   // namespace rendering::vulkan
