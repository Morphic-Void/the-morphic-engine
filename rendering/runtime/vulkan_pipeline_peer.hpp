
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_pipeline_peer.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    09 Dec 26
//
//  Two fixed triangle bundles and one one-shot native-child device scope.

#pragma once

#include "runtime/vulkan_pipeline_native.hpp"
#include "framework/threading/CBatchWork.hpp"

namespace rendering::vulkan
{

class CPrepPeer;
class CDeviceOwner;
struct SBaselineComparison;
bool pipeline_surface_geometry_only(const SBaselineComparison& comparison) noexcept;
struct SPipelineDescriptor
{
    std::uint32_t size{ sizeof(SPipelineDescriptor) }, version{ 1u };
    SWorkerLink link;
    std::uint64_t correlation{}, instance{}, device{}, device_grant{}, resource{}, epoch{};
    std::uint64_t source_hash{};
    SPipelineRecipe recipe;
    SDeviceResult::SIdentity selected;
    SSurfaceBinding surface;
    SPipelineDerivation stages[2];
    VkPipeline pipeline{};
    VkPipelineLayout layout{};
    VkRenderPass render_pass{};
    VkDescriptorSetLayout descriptor_set_layout{};
    EPipelineKind kind{};
    std::uint32_t stage_count{ 2u }, presentation{}, reserved{};
};
static_assert(std::is_trivially_copyable_v<SPipelineDescriptor>);

struct SPipelineResult
{
    EPipelineKind kind{};
    std::uint64_t correlation{}, resource{}, epoch{};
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
    std::uint64_t correlation{}, epoch{}, resources[2]{};
    std::uint64_t current[2]{};
    std::uint32_t occupied{}, exposed{}, accepted{}, closing{}, returned{};
    bool operation_pending{}, result_ready{}, job_pending{}, child_pending{}, effects_pending{}, fresh_check_required{};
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
    bool unresolved_children() const noexcept { return m_child_open; }
    const SPipelineDescriptor* acquire(const std::uint64_t resource) noexcept;
    bool release(const std::uint64_t resource) noexcept;
    std::uint64_t current(const EPipelineKind kind = EPipelineKind::graphics_triangle) const noexcept
    {
        return (kind <= EPipelineKind::compute_u32) ? m_current[static_cast<std::uint32_t>(kind)] : 0u;
    }
private:
    friend struct SPipelineTestAccess;
    struct SRecord
    {
        SPipelineMessage tuple;
        std::int32_t slot{ -1 };
        const SPipelineDescriptor* view{};
        std::uint32_t reads{};
        bool accepted{}, reply_sent{}, closing{}, closed_sent{}, returned_sent{};
    };
    bool eligible(const SPipelineDescriptor& descriptor) noexcept;
    CDeviceOwner& m_owner;
    SRecord m_records[2];
    SPipelineMessage m_child;
    SPipelineMessage m_refused;
    std::int32_t m_refused_slot{ -1 };
    std::int32_t m_child_slot{ -1 }, m_last_slot{ -1 };
    std::uint64_t m_current[2]{}, m_last_resource{}, m_last_retired{}, m_opened_grant{};
    bool m_child_open{}, m_child_reply{}, m_clean_reply{}, m_closed{}, m_lost{};
};

class CPipelinePrep final
{
public:
    CPipelinePrep(CPrepPeer& prep, threading::CBatchClient* const batch) noexcept : m_prep{ prep }, m_batch{ batch } {}
    EPipelineOutcome prepare(const std::uint64_t correlation, const SDeviceRequest& request,
        CBakedDocumentBlock&& sources, const EPipelineKind kind = EPipelineKind::graphics_triangle) noexcept;
    bool cancel(const std::uint64_t correlation) noexcept;
    EPipelineOutcome withdraw(const std::uint64_t resource, const bool invalidation = false) noexcept;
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
    bool effects(const std::uint64_t correlation, const SBaselineComparison& comparison, bool& complete) noexcept;
    std::uint64_t effect_epoch() const noexcept { return m_effect_epoch; }
    [[nodiscard]] const SPipelineDescriptor* hold_compute(const std::uint64_t resource) noexcept;
    [[nodiscard]] bool compute_available(const std::uint64_t resource) const noexcept;
    void release_compute(const std::uint64_t resource) noexcept;
private:
    friend struct SPipelineTestAccess;
    enum class EPhase { idle, ensure, ensuring, facts, access, acquiring, child, stages, native, offering, finish, result };
    enum class EScope { idle, send, waiting, open, cleaning, clean_wait, done, lost };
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
        std::int32_t slot{ -1 };
        std::uint64_t checked_epoch{};
        bool occupied{}, exposed{}, accepted{}, rejected{}, closing{}, invalidation{}, superseded{}, withdraw_sent{}, closed{}, returned{}, destroyed{};
        bool local_compute_pin{};
    };
    bool submit(const threading::FBatchWork function, void* const object) noexcept;
    void collect(const threading::EBatchCompletion completion) noexcept;
    void finish(const EPipelineOutcome outcome) noexcept;
    bool facts() noexcept;
    bool reserve_stage() noexcept;
    bool cleanup() noexcept;
    CPrepPeer& m_prep;
    threading::CBatchClient* const m_batch;
    EPhase m_phase{};
    EScope m_scope{};
    std::int64_t m_next_slot{};
    std::int32_t m_scope_slot{ -1 };
    std::uint64_t m_next_resource{}, m_last_correlation{}, m_epoch{ 1u }, m_compute_epoch{ 1u },
        m_barrier_serial{ 1u }, m_effect{}, m_effect_epoch{};
    std::uint64_t m_effect_resources[2]{};
    SRecord m_records[2];
    std::uint32_t m_active{}, m_stage{};
    CByteBuffer m_job_storage;
    SStage* m_job{};
    CBakedDocumentBlock m_sources;
    bundle::CBundleView m_bundle;
    shader::CCompileRequest m_compile;
    SDeviceRequest m_request;
    SDeviceResult m_device_result;
    SDeviceAccess m_access;
    SPipelineMessage m_child;
    SPipelineResult m_result;
    bool m_cancelled{}, m_closed{}, m_lost{}, m_queued{}, m_effect_pending{}, m_inhibit{}, m_epoch_exhausted{},
        m_buffer_obligation{};
};

}   // namespace rendering::vulkan
