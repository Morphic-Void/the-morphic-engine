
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
    if ((m_phase != EPhase::idle) || m_prep.compute().pending())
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
    std::uint32_t slot{};
    while ((slot < 2u) && m_records[slot].occupied) ++slot;
    if (slot == 2u) return EPipelineOutcome::busy;
    if ((m_next_slot > INT32_MAX) || (m_next_resource == UINT64_MAX))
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
    SRecord& record = m_records[slot];
    record = {};
    record.occupied = true;
    record.descriptor.link = m_prep.m_link;
    record.descriptor.correlation = correlation;
    record.descriptor.resource = ++m_next_resource;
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
    if ((m_phase == EPhase::idle) || (m_phase == EPhase::finish) || (m_phase == EPhase::result) ||
        (correlation != m_last_correlation) || m_cancelled)
    {
        return false;
    }
    m_cancelled = true;
    if (m_phase == EPhase::ensuring) (void)m_prep.m_devices.cancel();
    m_records[m_active].closing = true;
    return true;
}

EPipelineOutcome CPipelinePrep::withdraw(const std::uint64_t resource) noexcept
{
    for (SRecord& record : m_records)
    {
        if (record.occupied && record.accepted && (record.descriptor.resource == resource))
        {
            record.closing = true;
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
}

bool CPipelinePrep::pending() const noexcept
{
    if ((m_phase != EPhase::idle) || m_queued || m_prep.compute().holds_device())
    {
        return true;
    }
    for (const SRecord& record : m_records)
    {
        if (record.occupied) return true;
    }
    return false;
}

const SPipelineDescriptor* CPipelinePrep::prepared(const std::uint64_t resource, const EPipelineKind kind) const noexcept
{
    if (m_closed || m_lost) return nullptr;
    for (const SRecord& record : m_records)
    {
        if (record.occupied && record.accepted && !record.closing &&
            (record.descriptor.kind == kind) && (record.descriptor.resource == resource))
        {
            return &record.descriptor;
        }
    }
    return nullptr;
}

const SPipelineDescriptor* CPipelinePrep::compute_pipeline(const std::uint64_t resource,
    VkPhysicalDeviceMemoryProperties& memory, std::uint64_t& atom) const noexcept
{
    if (m_closed || m_lost) return nullptr;
    for (const SRecord& record : m_records)
    {
        if (record.accepted && !record.closing && record.atom &&
            (record.descriptor.resource == resource) && (record.descriptor.kind == EPipelineKind::compute_u32))
        {
            memory = record.memory;
            atom = record.atom;
            return &record.descriptor;
        }
    }
    return nullptr;
}
SPipelineStatus CPipelinePrep::status() const noexcept
{
    SPipelineStatus value;
    value.correlation = m_last_correlation;
    value.operation_pending = m_phase != EPhase::idle;
    value.result_ready = m_phase == EPhase::result;
    value.job_pending = m_queued;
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
    }
    return value;
}

bool CPipelinePrep::facts() noexcept
{
    const SSelectionView* view{};
    const SDeviceResult::SIdentity& selected = m_device_result.selected;
    const SSelectionView& discovered = m_prep.m_devices.m_selection;
    const bool operational = (discovered.capture == selected.capture) && (discovered.owner == selected.owner);
    if (operational) view = &discovered;
    const EDeviceOutcome outcome = operational ? EDeviceOutcome::success :
        m_prep.m_audit.pin_selection(m_prep.m_link, m_device_result.instance, selected.owner, selected.capture, view);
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
    if (valid && (descriptor.kind == EPipelineKind::compute_u32))
    {
        SComputeRequirements required;
        required.local[0] = 64u;
        required.groups[0] = 4u;
        required.storage_bytes = 1024u;
        valid = device->properties.limits.nonCoherentAtomSize &&
            (compute_eligibility(*view->facts, *device, required).status == EEligibility::eligible);
        if (valid)
        {
            m_records[m_active].memory = device->memory;
            m_records[m_active].atom = device->properties.limits.nonCoherentAtomSize;
        }
    }
    const bool returned = operational || m_prep.m_audit.return_selection(m_prep.m_link, selected.capture, m_device_result.instance);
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
    if (descriptor.presentation || ((descriptor.kind == EPipelineKind::graphics_triangle) && m_device_result.surface))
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

EPipelineOutcome CPipelinePrep::reserve_stage() noexcept
{
    if (!m_compile.entries.count())
    {
        const bool compute = m_records[m_active].descriptor.kind == EPipelineKind::compute_u32;
        const std::uint32_t count = compute ? 1u : 2u;
        if (!m_compile.entries.initialise(count))
        {
            return EPipelineOutcome::allocation_failed;
        }
        for (std::uint32_t i = 0u; i < count; ++i)
        {
            shader::SEntry& entry = m_compile.entries[i];
            if (!entry.source_path.set(compute ? "compute_u32.hlsl" : "triangle.hlsl") ||
                !entry.entry_point.set(compute ? "compute_u32" : (i ? "triangle_ps" : "triangle_vs")))
            {
                return EPipelineOutcome::allocation_failed;
            }
            entry.stage = compute ? shader::EStage::compute : (i ? shader::EStage::pixel : shader::EStage::vertex);
            entry.options.optimisation = shader::EOptimisation::level_3;
            entry.options.debug = shader::EDebug::none;
            entry.options.warnings_as_errors = true;
        }
    }
    if (!m_job_storage.resize(sizeof(SStage), alignof(SStage)))
    {
        return EPipelineOutcome::allocation_failed;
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
    using shader_conditioning::EPreparation;
    switch (prepared)
    {
        case EPreparation::ready:
        {
            return m_job->reflect.prepare() ? EPipelineOutcome::success : EPipelineOutcome::allocation_failed;
        }
        case EPreparation::compiler_unavailable:
        {
            shader::CShaderCompileReport& report = m_result.original[m_stage].compilation;
            report.member = m_stage;
            report.stage = m_compile.entries[m_stage].stage;
            report.status = shader::EStatus::compiler_unavailable;
            return EPipelineOutcome::compilation_failed;
        }
        case EPreparation::limit_exceeded:
        {
            return EPipelineOutcome::limit;
        }
        case EPreparation::allocation_failed:
        {
            return EPipelineOutcome::allocation_failed;
        }
        default:
        {
            return EPipelineOutcome::invalid_request;
        }
    }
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
            record.descriptor.objects = record.native.handles;
            m_phase = EPhase::offering;
        }
    }
    if (m_cancelled || m_closed) finish(EPipelineOutcome::cancelled);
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
        if (record.closing && !record.exposed)
        {
            record.native.destroy();
            record = {};
        }
        any |= record.occupied;
    }
    CDevicePrep& device = m_prep.m_devices;
    if (!any && !m_prep.compute().holds_device() && device.m_child_hold)
    {
        device.m_child_hold = false;
        m_access.children->store(false, std::memory_order_release);
        m_access = {};
        if (device.m_returning) device.return_access();
    }
    return true;
}

bool CPipelinePrep::progress(bool& continuation) noexcept
{
    if (m_queued) return true;
    if (m_lost) return true;
    CDevicePrep& device = m_prep.m_devices;
    if (device.m_returning && device.m_child_hold)
    {
        (void)cancel(m_last_correlation);
        for (SRecord& record : m_records) record.closing = true;
    }
    const EPhase previous_phase = m_phase;
    const std::uint32_t previous_stage = m_stage;
    if ((m_phase != EPhase::idle) && (m_phase != EPhase::result) && (m_phase != EPhase::finish) &&
        (m_phase != EPhase::ensuring) && (m_cancelled || m_closed))
    {
        finish(EPipelineOutcome::cancelled);
    }
    switch (m_phase)
    {
        case EPhase::ensure:
        {
            // Reuse typed facts on the established device. The owner still
            // checks enabled families and any live presentation requirements.
            const SDeviceResult::SIdentity& selected = device.m_selected;
            if (selected.capture && (selected.capture == device.m_selection.capture) &&
                (device.m_selection.instance == m_request.instance) && m_prep.m_view && !m_prep.m_close_access &&
                ((m_request.selection == EDeviceSelection::automatic) ||
                    ((m_request.selection == EDeviceSelection::uuid) &&
                    !std::memcmp(m_request.uuid, selected.uuid, VK_UUID_SIZE))))
            {
                m_request.selection = EDeviceSelection::current;
                m_request.owner = selected.owner;
                m_request.capture = selected.capture;
                m_request.local = selected.local;
                std::memset(m_request.uuid, 0, sizeof(m_request.uuid));
            }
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
            device.m_child_hold = true;
            m_access.children->store(true, std::memory_order_release);
            m_records[m_active].slot = static_cast<std::int32_t>(m_next_slot++);
            m_phase = EPhase::stages;
            break;
        }
        case EPhase::stages:
        {
            const EPipelineOutcome prepared = reserve_stage();
            if (prepared != EPipelineOutcome::success) finish(prepared);
            else if (!submit(&SStage::execute, m_job))
            {
                return false;
            }
            break;
        }
        case EPhase::native:
        {
            SRecord& record = m_records[m_active];
            if (device.m_returning) finish(EPipelineOutcome::closing);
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
            if ((m_result.outcome == EPipelineOutcome::success) || !record.occupied)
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
        if (record->accepted) return accepted;
        // Publication of acceptance transfers custody, even if waking Prep failed.
        // The private job remains responsible only for a rejected candidate.
        record->accepted = accepted;
        if (accepted)
        {
            record->native = {};
            record->descriptor.objects = {};
            for (SRecord& previous : m_records)
            {
                if ((&previous != record) && previous.accepted &&
                    (previous.descriptor.kind == record->descriptor.kind))
                {
                    previous.closing = previous.withdraw_sent = true;
                }
            }
        }
        else record->exposed = false;
        if (record == &m_records[m_active])
        {
            m_result.accepted = accepted;
            finish(m_cancelled ? EPipelineOutcome::cancelled :
                (accepted ? EPipelineOutcome::success : EPipelineOutcome::rejected));
        }
        return true;
    }
    if ((message.kind == EPipelineMessage::retired) && record->accepted)
    {
        *record = {};
        return true;
    }
    return false;
}

bool CPipelinePrep::service(const modules::CCommunication& communication, const connections::SToken token) noexcept
{
    if (m_lost) return true;
    const modules::SDestination destination{ modules::SDestination::EKind::connection, {}, token };
    for (SRecord& record : m_records)
    {
        if (!record.occupied) continue;
        SPipelineMessage message;
        message.instance = record.descriptor.instance;
        message.device = record.descriptor.device;
        message.identity = record.descriptor.resource;
        if ((&record == &m_records[m_active]) && (m_phase == EPhase::offering) && !record.exposed && !record.closing)
        {
            message.kind = EPipelineMessage::offer;
            message.descriptor = &record.descriptor;
            message.descriptor_size = sizeof(record.descriptor);
        }
        else if (record.accepted && record.closing && !record.withdraw_sent)
        {
            message.kind = EPipelineMessage::withdraw;
        }
        else continue;
        const modules::ESubmission sent = communication.submit(destination, threading::make_pod_message(record.slot, message));
        if (modules::accepted(sent))
        {
            MV_LOG(info, "Vulkan pipeline published resource kind {} instance {} device {} resource {}", static_cast<unsigned>(message.kind),
                message.instance, message.device, message.identity);
            if (message.kind == EPipelineMessage::offer) record.exposed = true;
            else record.withdraw_sent = true;
        }
        if ((sent != modules::ESubmission::accepted) && (sent != modules::ESubmission::busy))
        {
            return false;
        }
        if (sent == modules::ESubmission::busy) return true;
    }
    return true;
}

}   // namespace rendering::vulkan
