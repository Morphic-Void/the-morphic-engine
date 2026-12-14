
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_pipeline_peer.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    09 Dec 26
//
// Two shared pipeline slots. Rendering takes custody on published acceptance.

#pragma once

#include "runtime/vulkan/pipeline/vulkan_pipeline_native.hpp"
#include "framework/threading/CBatchWork.hpp"
#include "containers/TInstance.hpp"

namespace rendering::vulkan
{

class CPrepPeer;
class CDeviceOwner;

//==============================================================================
//  Pipeline handoff and status
//==============================================================================

struct SPipelineDescriptor
{
    std::uint32_t size{ sizeof(SPipelineDescriptor) }, version{ 1u };
    SWorkerLink link;
    std::uint64_t correlation{}, instance{}, device{}, device_grant{}, resource{};
    std::uint64_t source_hash{};
    SPipelineRecipe recipe;
    SDeviceResult::SIdentity selected;
    SSurfaceBinding surface;
    SPipelineDerivation stages[2];
    SPipelineObjects objects;
    EPipelineKind kind{};
    std::uint32_t stage_count{ 2u }, presentation{}, reserved{};
};
static_assert(std::is_trivially_copyable_v<SPipelineDescriptor>);
static_assert(offsetof(SPipelineDescriptor, size) == 0u);
static_assert(offsetof(SPipelineDescriptor, version) == 4u);

struct SPipelineResult
{
    EPipelineKind kind{};
    std::uint64_t correlation{}, resource{};
    EPipelineOutcome outcome{ EPipelineOutcome::not_pending };
    SDeviceFailure device;
    SPipelineNativeResult native;
    SPipelineArtifactDiagnostic artifact;
    SPipelineDerivation derivation[2];
    threading::SBatchSubmission submission;
    threading::EBatchCompletion completion{};
    bool created{}, accepted{}, cleanup_complete{};
    shader_conditioning::CCompileReflectReport original[2];
    shader::CShaderCompileReport runtime[2];
};

struct SPipelineStatus
{
    std::uint64_t correlation{}, resources[2]{};
    std::uint64_t current[2]{};
    std::uint32_t occupied{}, exposed{}, accepted{}, closing{};
    bool operation_pending{}, result_ready{}, job_pending{};
};

//==============================================================================
//  Pipeline installation and retirement
//==============================================================================

// Rendering owns this snapshot from installation through the last native use.
struct SInstalledPipeline : SPipelineDescriptor
{
    SDeviceQueues queues;
};

class CPipelineConsumer final
{
public:
    explicit CPipelineConsumer(CDeviceOwner& owner) noexcept : m_owner{ owner } {}
    bool receive(const threading::CErasedPodMsg& message) noexcept;
    bool service(const modules::CCommunication& communication, const connections::SToken token) noexcept;
    void close() noexcept;
    void drain() noexcept;
    void lost() noexcept;
    bool pending() const noexcept;
    bool reading() const noexcept;
    bool unresolved_children() const noexcept;
    const SInstalledPipeline* acquire(const std::uint64_t resource) noexcept;
    bool release(const std::uint64_t resource) noexcept;
    std::uint64_t current(const EPipelineKind kind = EPipelineKind::graphics_triangle) const noexcept
    {
        for (const SRecord& record : m_records)
        {
            if (record.accepted && record.reply_sent && !record.closing && (record.installed.kind == kind))
            {
                return record.tuple.identity;
            }
        }
        return 0u;
    }
private:
    friend struct SPipelineTestAccess;
    struct SRecord
    {
        SPipelineMessage tuple;
        std::int32_t slot{ -1 };
        SInstalledPipeline installed;
        std::uint32_t reads{};
        bool accepted{}, reply_sent{}, closing{};
    };
    bool eligible(const SPipelineDescriptor& descriptor) noexcept;
    CDeviceOwner& m_owner;
    SRecord m_records[2];
    std::int32_t m_last_slot{ -1 };
    std::uint64_t m_last_resource{};
    bool m_closed{}, m_lost{};
};

class CPipelinePrep final
{
public:
    CPipelinePrep(CPrepPeer& prep, threading::CBatchClient* const batch) noexcept : m_prep{ prep }, m_batch{ batch } {}
    EPipelineOutcome prepare(const std::uint64_t correlation, const SDeviceRequest& request,
        CBakedDocumentBlock&& sources, const EPipelineKind kind = EPipelineKind::graphics_triangle) noexcept;
    bool cancel(const std::uint64_t correlation) noexcept;
    EPipelineOutcome withdraw(const std::uint64_t resource) noexcept;
    bool take_result(SPipelineResult& result) noexcept;
    bool complete(const threading::SBatchResponse response) noexcept;
    bool receive(const threading::CErasedPodMsg& message) noexcept;
    bool progress(bool& continuation) noexcept;
    bool service(const modules::CCommunication& communication, const connections::SToken token) noexcept;
    void close() noexcept;
    void lost() noexcept;
    bool pending() const noexcept;
    SPipelineStatus status() const noexcept;
    bool reading() const noexcept { return m_queued; }
    const SPipelineDescriptor* prepared(const std::uint64_t resource, const EPipelineKind kind) const noexcept;
    const SPipelineDescriptor* compute_pipeline(const std::uint64_t resource,
        VkPhysicalDeviceMemoryProperties& memory, std::uint64_t& atom) const noexcept;
private:
    friend struct SPipelineTestAccess;
    enum class EPhase { idle, ensure, ensuring, facts, access, acquiring, stages, native, offering, finish, result };

    struct SStage
    {
        shader_conditioning::CCompileReflectJob compile;
        shader_reflection::CReflection reflect;
        shader::CShaderCompileReport runtime;
        shader_reflection::CResult reflection;
        SPipelineDerivation derivation;
        SPipelineArtifactDiagnostic diagnostic;
        EPipelineArtifact outcome{ EPipelineArtifact::invalid_report };
        static void MV_STD_ABI_CALL execute(void* const object) noexcept;
    };

    struct SRecord
    {
        SPipelineDescriptor descriptor;
        CPipelineNativeJob native;
        VkPhysicalDeviceMemoryProperties memory{};
        std::uint64_t atom{};
        std::int32_t slot{ -1 };
        bool occupied{}, exposed{}, accepted{}, closing{}, withdraw_sent{};
    };
    bool submit(const threading::FBatchWork function, void* const object) noexcept;
    void collect(const threading::EBatchCompletion completion) noexcept;
    void finish(const EPipelineOutcome outcome) noexcept;
    bool facts() noexcept;
    EPipelineOutcome reserve_stage() noexcept;
    bool cleanup() noexcept;
    CPrepPeer& m_prep;
    threading::CBatchClient* const m_batch;
    EPhase m_phase{};
    std::int64_t m_next_slot{};
    std::uint64_t m_next_resource{}, m_last_correlation{};
    SRecord m_records[2];
    std::uint32_t m_active{}, m_stage{};
    TInstance<SStage> m_job;
    CBakedDocumentBlock m_sources;
    bundle::CBundleView m_bundle;
    shader::CCompileRequest m_compile;
    SDeviceRequest m_request;
    SDeviceResult m_device_result;
    SDeviceAccess m_access;
    SPipelineResult m_result;
    bool m_cancelled{}, m_closed{}, m_lost{}, m_queued{};
};

}   // namespace rendering::vulkan
