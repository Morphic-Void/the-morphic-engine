
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_session.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    09 Dec 26
//
//  One explicit triangle conversation and its Rendering-owned native obligations.

#pragma once

#include "runtime/vulkan_pipeline_peer.hpp"

namespace rendering::vulkan
{

struct SSessionStart
{
    std::uint32_t size{ sizeof(SSessionStart) }, version{ 1u };
    std::uint64_t resource{}, frame_budget{}, effect_epoch{ 1u };
    SSurfaceBinding binding;
    std::uint64_t owner{}, capture{};
    std::uint32_t local{}, reserved{};
};
enum class ESessionCall : std::uint32_t
{
    none, swapchain, images, pool, command_buffer, acquire_semaphore, graphics_fence,
    image_view, framebuffer, render_semaphore, present_fence, acquire, reset_commands,
    begin_commands, end_commands, reset_graphics, submit, reset_present, present,
    graphics_status, present_status, release_image, cleanup_submit
};
struct SSessionFailure
{
    ESessionCall operation{};
    VkResult native{ VK_SUCCESS };
};
struct SSessionResult
{
    std::uint32_t size{ sizeof(SSessionResult) }, version{ 1u };
    std::uint64_t instance{}, device{}, session{}, resource{}, effect_epoch{};
    SSurfaceBinding binding;
    ESessionOutcome outcome{};
    SSessionFailure first_failure, cleanup_failure;
    std::uint32_t graphics_family{ k_no_queue }, present_family{ k_no_queue };
    EMaintenance maintenance{};
    VkFormat format{ VK_FORMAT_UNDEFINED };
    VkColorSpaceKHR colour_space{ VK_COLOR_SPACE_SRGB_NONLINEAR_KHR };
    VkExtent2D extent{};
    std::uint32_t session_cleanup_complete{}, reserved{};
    std::uint64_t acquired{}, submitted{}, accepted_presents{}, graphics_completed{}, presentation_released{}, rebuilds{}, swapchain_generation{};
};
struct SSessionStatus
{
    bool pending{}, closing{}, result_ready{};
    SSessionResult last_copied;
};
static_assert(sizeof(SSessionStart) == 88u);
static_assert(sizeof(SSessionResult) == 192u);
static_assert(std::is_trivially_copyable_v<SSessionStart>);
static_assert(std::is_trivially_copyable_v<SSessionResult>);

struct SSessionDispatch
{
    PFN_vkCreateSwapchainKHR create_swapchain{};
    PFN_vkDestroySwapchainKHR destroy_swapchain{};
    PFN_vkGetSwapchainImagesKHR images{};
    PFN_vkCreateCommandPool create_pool{};
    PFN_vkDestroyCommandPool destroy_pool{};
    PFN_vkAllocateCommandBuffers allocate_commands{};
    PFN_vkResetCommandPool reset_pool{};
    PFN_vkCreateSemaphore create_semaphore{};
    PFN_vkDestroySemaphore destroy_semaphore{};
    PFN_vkCreateFence create_fence{};
    PFN_vkDestroyFence destroy_fence{};
    PFN_vkGetFenceStatus fence_status{};
    PFN_vkResetFences reset_fences{};
    PFN_vkCreateImageView create_view{};
    PFN_vkDestroyImageView destroy_view{};
    PFN_vkCreateFramebuffer create_framebuffer{};
    PFN_vkDestroyFramebuffer destroy_framebuffer{};
    PFN_vkAcquireNextImageKHR acquire{};
    PFN_vkBeginCommandBuffer begin{};
    PFN_vkEndCommandBuffer end{};
    PFN_vkCmdBeginRenderPass begin_pass{};
    PFN_vkCmdEndRenderPass end_pass{};
    PFN_vkCmdSetViewport viewport{};
    PFN_vkCmdSetScissor scissor{};
    PFN_vkCmdBindPipeline bind{};
    PFN_vkCmdDraw draw{};
    PFN_vkCmdPipelineBarrier barrier{};
    PFN_vkQueueSubmit submit{};
    PFN_vkQueuePresentKHR present{};
    PFN_vkReleaseSwapchainImagesKHR release_khr{};
    PFN_vkReleaseSwapchainImagesEXT release_ext{};
    static constexpr std::uint32_t k_entries = 30u;
    bool resolve(const SDeviceAccess& access, const std::uint32_t index) noexcept;
};

struct SSessionSetup
{
    SDeviceAccess access;
    VkSurfaceKHR surface{};
    VkQueue graphics{}, present{};
    SDeviceQueues queues;
    SSurfaceConfiguration configuration;
    VkPipeline pipeline{};
    VkRenderPass render_pass{};
    bool rebuild_suboptimal{ true };
};

// No destructor performs native cleanup. An unresolved operation deliberately
// retains its parents; CPU callback completion is not a completion proof.
class CSessionNative final
{
public:
    bool begin(const SSessionSetup& setup, SSessionResult& result) noexcept;
    void close() noexcept { m_draining = true; }
    bool progress(const std::uint64_t now, const bool admission, bool& immediate,
        const std::uint64_t deadline = UINT64_MAX) noexcept;
    bool completions(const std::uint64_t now, const std::uint64_t deadline) noexcept;
    bool pending() const noexcept { return m_active; }
    bool acquired() const noexcept { return m_acquired; }
    bool retained() const noexcept { return m_ambiguous; }
    bool rebuild_requested() const noexcept { return m_rebuild; }
    bool outdated() const noexcept { return m_outdated; }
    std::uint64_t next_wake(const std::uint64_t now) const noexcept;
private:
    friend struct SSessionTestAccess;
    enum class EStep
    {
        resolve, swapchain, image_count, image_fill, pool, allocate, acquire_semaphore, graphics_fence,
        view, framebuffer, render_semaphore, present_fence, ready, reset_commands, begin_commands,
        begin_pass, viewport, scissor, bind, draw, end_pass, barrier, end_commands, reset_graphics,
        submit, reset_present, present, drain, destroy_commands, destroy_framebuffer, destroy_view,
        destroy_render_semaphore, destroy_present_fence, destroy_acquire_semaphore, destroy_graphics_fence,
        destroy_swapchain, done
    };
    struct SImage
    {
        VkImage image{};
        VkImageView view{};
        VkFramebuffer framebuffer{};
        VkSemaphore finished{};
        VkFence presented{};
        bool presentation_pending{};
    };
    struct SStepTiming;
    bool failure(const VkResult value, const ESessionCall call, const bool cleanup = false) noexcept;
    void defer(const std::uint64_t now) noexcept;
    void diagnose(const std::uint64_t now) noexcept;
    bool completion_pending() const noexcept;
    bool poll_completions(const std::uint64_t now) noexcept;
    bool poll(const std::uint64_t now, bool& immediate) noexcept;
    bool drain(const std::uint64_t now, bool& immediate) noexcept;
    SSessionSetup m_setup;
    SSessionDispatch m_api;
    SSessionResult* m_result{}; // Local stable owner storage, never remote backing.
    SImage m_images[16];
    VkImage m_image_handles[16]{};
    VkSwapchainKHR m_swapchain{};
    VkCommandPool m_pool{};
    VkCommandBuffer m_commands{};
    VkSemaphore m_acquired_semaphore{};
    VkFence m_graphics_fence{};
    EStep m_step{};
    std::uint32_t m_count{}, m_index{}, m_cursor{}, m_attempts{}, m_cleanup_step{}, m_completion_cursor{};
    std::uint64_t m_poll_deadline{ UINT64_MAX }, m_progress_time{}, m_diagnostic_time{};
    bool m_active{}, m_draining{}, m_ambiguous{}, m_lost{}, m_rebuild{}, m_outdated{}, m_acquired{},
        m_acquire_signal{}, m_graphics_pending{}, m_draw_submitted{}, m_cleanup_submitted{}, m_recorded{};
};

class CSessionOwner final
{
public:
    explicit CSessionOwner(CDeviceOwner& owner) noexcept : m_owner{ owner } {}
    bool receive(const threading::CErasedPodMsg& message, const bool peer_closed) noexcept;
    bool service(const modules::CCommunication& communication, const connections::SToken token) noexcept;
    bool progress(bool& continuation) noexcept;
    void close(const ESessionOutcome outcome = ESessionOutcome::closing) noexcept;
    void lost() noexcept;
    bool retired() noexcept;
    bool pending() const noexcept;
    bool native_pending() const noexcept { return m_native.pending() || m_pin; }
    bool uses(const std::uint64_t resource) const noexcept { return m_pin && (m_request.resource == resource); }
    std::uint64_t epoch() const noexcept { return m_epoch; }
    void ensured(const SDevicePlan& plan, const std::uint64_t epoch) noexcept;
    void ensure_started() noexcept { m_ensure_epoch = 0u; }
    bool ensure_admissible() const noexcept;
    void inhibit(const std::uint64_t epoch, const EExecutionReason reason) noexcept;
    void unexposed_epoch(const std::uint64_t epoch) noexcept;
    std::uint64_t next_wake() const noexcept;
private:
    friend struct SSessionTestAccess;
    enum class EPhase { idle, observe, query, native, result, retained };
    bool admit(const SSessionMessage& message, const SSessionStart& request) noexcept;
    void finish(const ESessionOutcome outcome) noexcept;
    bool query(bool& continuation) noexcept;
    void native_failure() noexcept;
    CDeviceOwner& m_owner;
    CSessionNative m_native;
    CSurfaceQuery m_query;
    SPipelineDescriptor m_bundle;
    SSessionStart m_request;
    SSessionResult m_result, m_busy_result;
    SSessionMessage m_tuple, m_busy_tuple, m_last_tuple, m_last_busy_tuple;
    SDevicePlan m_ensure;
    SAuditFacts m_facts;
    SAuditDevice m_fact_device;
    platform::windows::SWindowSnapshot m_snapshot;
    SSurfaceBinding m_binding;
    SSurfaceConfiguration m_configuration, m_last_rebuilt;
    EPhase m_phase{};
    std::int32_t m_slot{ -1 }, m_last_slot{ -1 }, m_returned_slot{ -1 }, m_busy_slot{ -1 },
        m_returned_busy_slot{ -1 };
    std::uint64_t m_last_session{}, m_epoch{ 1u }, m_ensure_epoch{}, m_boundary_capture{}, m_poll_deadline{ UINT64_MAX };
    std::uint32_t m_query_attempts{};
    std::uint64_t m_wait_revision{}, m_next_generation{};
    bool m_pin{}, m_reserved{}, m_closed{}, m_lost{}, m_exposed{}, m_busy_exposed{}, m_gate_closed{},
        m_have_rebuilt{}, m_rebuilding{}, m_paused_outdated{}, m_refresh{};
};

class CSessionPrep final
{
public:
    explicit CSessionPrep(CPrepPeer& prep) noexcept : m_prep{ prep } {}
    ESessionOutcome start(const std::uint64_t resource, const SDeviceRequest& request, const std::uint64_t frame_budget) noexcept;
    bool stop(const bool cancel = false) noexcept;
    bool take_result(SSessionResult& result) noexcept;
    SSessionStatus status() const noexcept;
    bool progress(bool& continuation) noexcept;
    bool receive(const threading::CErasedPodMsg& message) noexcept;
    bool gate_reply(const threading::CErasedPodMsg& message) noexcept;
    bool service(const modules::CCommunication& communication, const connections::SToken token) noexcept;
    bool inhibit(const std::uint64_t serial, const std::uint32_t scope, const EExecutionReason reason,
        const std::uint64_t instance, const std::uint64_t device) noexcept;
    bool effects_complete(const std::uint64_t epoch) const noexcept;
    bool operation_pending() const noexcept { return (m_phase != EPhase::idle) || m_return_pending; }
    bool compute_gate_pending() const noexcept
    {
        return (m_gate_pending && ((m_gate.scope & k_execution_compute) != 0u)) ||
            (m_latest_pending && ((m_latest.scope & k_execution_compute) != 0u));
    }
    bool graphics_gate_pending() const noexcept
    {
        return (m_gate_pending && ((m_gate.scope & k_execution_graphics) != 0u)) ||
            (m_latest_pending && ((m_latest.scope & k_execution_graphics) != 0u));
    }
    std::uint64_t compute_epoch() const noexcept { return m_compute_epoch; }
    void close() noexcept;
    void lost() noexcept;
    void retired() noexcept;
    bool pending() const noexcept;
private:
    friend struct SSessionTestAccess;
    enum class EPhase { idle, ensuring, send, waiting, result };
    void local_result(const ESessionOutcome outcome) noexcept;
    CPrepPeer& m_prep;
    SSessionStart m_request;
    SSessionMessage m_tuple;
    SSessionResult m_result, m_last_copied;
    SExecutionGate m_gate, m_latest;
    EPhase m_phase{};
    std::int64_t m_next_slot{};
    std::int32_t m_slot{ -1 }, m_gate_slot{ -1 }, m_ensure_slot{ -1 };
    std::uint64_t m_next_session{}, m_epoch{ 1u }, m_compute_epoch{ 1u }, m_acknowledged{ 1u };
    bool m_closed{}, m_lost{}, m_stop{}, m_cancel{}, m_stop_sent{}, m_consumed{}, m_return_pending{},
        m_gate_pending{}, m_gate_published{}, m_latest_pending{};
};

}   // namespace rendering::vulkan
