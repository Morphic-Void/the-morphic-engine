
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_device.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    08 Dec 26
//
//  Bounded device purposes, actual-surface evidence and Rendering-owned device setup.

#pragma once

#include "runtime/vulkan/device/vulkan_audit_selection.hpp"
#include "runtime/worker_link.hpp"
#include "framework/platform/window.hpp"
#include <atomic>

namespace rendering::vulkan
{

//==============================================================================
//  Device requirements and selection
//==============================================================================

inline constexpr std::uint32_t k_purpose_compute = 1u, k_purpose_graphics = 2u, k_purpose_presentation = 4u;
inline constexpr std::uint32_t k_purpose_mask = 7u, k_no_queue = UINT32_MAX;
enum class EMaintenance : std::uint32_t { none, khr, ext };

enum class EDeviceOutcome : std::uint32_t
{
    success, busy, cancelled, stale, invalid_request, unsupported, unresolved, ambiguous,
    absent, ineligible, explicit_required, instance_transition_required, device_transition_required,
    allocation_failed, limit, query_failed, surface_lost, creation_failed, dispatch_failed,
    cleanup_pending, cleanup_failed, exhausted
};

enum class EDeviceSelection : std::uint32_t { automatic, uuid, current };

struct SDeviceLimits
{
    std::uint32_t attempts{ 3u }, devices{ 64u }, queues{ 256u }, formats{ 256u }, modes{ 64u }, calls{ 8192u };
    [[nodiscard]] bool valid() const noexcept;
};

struct SDeviceRequest
{
    std::uint32_t size{ sizeof(SDeviceRequest) }, version{ 1u };
    std::uint64_t instance{}, device{}, owner{}, capture{};
    std::uint32_t purposes{}, local{};
    EDeviceSelection selection{};
    std::uint32_t reserved{};
    std::uint8_t uuid[VK_UUID_SIZE]{};
    SDeviceLimits limits;
    [[nodiscard]] bool valid() const noexcept;
};

struct SSelectionView
{
    std::uint32_t size{ sizeof(SSelectionView) }, version{ 1u };
    SWorkerLink link;
    std::uint64_t owner{}, capture{}, instance{};
    const SAuditFacts* facts{};
    const VkPhysicalDevice* devices{};
    std::uint32_t count{}, reserved{};
};

//==============================================================================
//  Device queues and enabled features
//==============================================================================

struct SDeviceQueues
{
    std::uint32_t graphics{ k_no_queue }, present{ k_no_queue }, compute{ k_no_queue };
    std::uint32_t count{}, families[3]{ k_no_queue, k_no_queue, k_no_queue };
};

struct SEnabledDeviceProfile
{
    // Immutable creation-time native enablement and purpose/role provenance.
    // Other requests are checked against fresh eligibility and these created
    // families; the original role labels are not a workload admission mask.
    std::uint32_t purposes{}, api{};
    EMaintenance maintenance{};
    std::uint32_t swapchain_maintenance{};
    SDeviceQueues queues;
};

//==============================================================================
//  Surface configuration and presentation support
//==============================================================================

struct SSurfaceConfiguration
{
    VkSurfaceFormatKHR format{};
    VkPresentModeKHR mode{ VK_PRESENT_MODE_FIFO_KHR };
    VkExtent2D extent{};
    std::uint32_t images{}, layers{ 1u };
    VkImageUsageFlags usage{ VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT };
    VkSurfaceTransformFlagBitsKHR transform{};
    VkCompositeAlphaFlagBitsKHR alpha{};
    std::uint32_t drawable_pending{};
};

struct SSurfaceBinding
{
    std::uint64_t provider{}, window{}, surface{}, revision{};
};

struct SSurfaceEvidence
{
    SSurfaceBinding binding;
    VkSurfaceCapabilitiesKHR capabilities{};
    TPodVector<VkBool32> support;
    TPodVector<VkSurfaceFormatKHR> formats;
    TPodVector<VkPresentModeKHR> modes;
    bool complete{};
};

//==============================================================================
//  Device plan, access and results
//==============================================================================

struct SDevicePlan
{
    VkPhysicalDevice physical{};
    std::uint64_t owner{}, capture{}, instance{};
    std::uint32_t local{};
    VkPhysicalDeviceIDProperties identity{};
    SEnabledDeviceProfile enabled;
    SSurfaceConfiguration surface;
    SSurfaceBinding binding;
};

struct SDeviceAccess
{
    std::uint32_t size{ sizeof(SDeviceAccess) }, version{ 1u };
    std::uint64_t generation{}, instance{};
    SEnabledDeviceProfile enabled;
    std::uint32_t reserved{};
    VkDevice device{};
    PFN_vkGetDeviceProcAddr resolve{};
    // Prep sets this before dispatch. Peer retirement alone cannot prove
    // that children were destroyed after a lost connection.
    std::atomic<bool>* children{};
    [[nodiscard]] bool same_dispatch(const SDeviceAccess& other) const noexcept
    {
        return generation && (generation == other.generation) && (instance == other.instance) &&
            (device == other.device) && (resolve == other.resolve) &&
            (enabled.maintenance == other.enabled.maintenance);
    }
};

struct SDeviceFailure
{
    EDeviceOutcome outcome{ EDeviceOutcome::success };
    VkResult native{ VK_SUCCESS };
    std::uint32_t has_native{}, calls{};
    std::uint64_t requested{}, allowed{};
    const char* operation{}; // Static engine text, not driver-owned memory.
#if UINTPTR_MAX == UINT32_MAX
    std::uint32_t pointer_padding{};
#endif
};

struct SDeviceResult
{
    std::uint32_t size{ sizeof(SDeviceResult) }, version{ 1u };
    std::uint64_t instance{}, generation{}, previous{};
    EControl operation{};
    std::uint8_t reserved[3]{};
    std::uint32_t old_retired{}, cleanup_complete{ 1u };
    std::uint32_t failure_padding{};
    SDeviceFailure failure;
    SEnabledDeviceProfile enabled;
    std::uint32_t profile_padding{};
    std::uint64_t provider{}, window{}, surface{}, observation{};
    // Latest service outcome and local session identity, not native-window absence.
    std::uint32_t window_status{}, drawable_pending{};
    // The operation's selected target, even if creation failed or another device
    // remains active. With no new selection, status describes the active device's
    // creation provenance; that capture need not still be current.
    struct SIdentity
    {
        std::uint64_t owner{}, capture{};
        std::uint32_t local{}, reserved{};
        std::uint8_t uuid[VK_UUID_SIZE]{}, luid[VK_LUID_SIZE]{};
        std::uint32_t luid_valid{}, node_mask{};
    } selected;
    // An undefined format means no configuration validated for this exact current
    // session observation. Status does not relabel creation-time surface evidence.
    SSurfaceConfiguration configuration;
    std::uint32_t candidate_count{};
    struct SCandidate
    {
        std::uint32_t local{};
        EEligibility eligibility{ EEligibility::unresolved };
        EEligibilityReason reason{ EEligibilityReason::missing_queries };
        std::uint8_t reserved[2]{};
        SDeviceFailure failure;
    } candidates[64];
};

[[nodiscard]] std::uint32_t device_purposes(const std::uint32_t requested) noexcept;
[[nodiscard]] SEligibility device_eligibility(const SAuditFacts& facts, const SAuditDevice& device,
    const std::uint32_t purposes) noexcept;
[[nodiscard]] EDeviceOutcome choose_device_queues(const SAuditFacts& facts, const SAuditDevice& device,
    const std::uint32_t purposes, const SSurfaceEvidence* const surface, SDeviceQueues& queues) noexcept;
[[nodiscard]] EDeviceOutcome choose_surface_configuration(const SAuditFacts& facts, const SAuditDevice& device,
    const SSurfaceEvidence& evidence, const platform::windows::SWindowSnapshot& window, SSurfaceConfiguration& configuration) noexcept;
[[nodiscard]] bool enabled_device_satisfies(const SEnabledDeviceProfile& actual, const SEnabledDeviceProfile& required) noexcept;
[[nodiscard]] bool enabled_device_valid(const SEnabledDeviceProfile& profile) noexcept;
[[nodiscard]] bool device_result_valid(const SDeviceResult& result) noexcept;

//==============================================================================
//  Surface queries and device lifetime
//==============================================================================

class CSurfaceQuery final
{
public:
    [[nodiscard]] bool begin(const SAccess& access, const VkPhysicalDevice physical, const VkSurfaceKHR surface,
        const std::uint32_t queues, const SDeviceLimits limits, const std::uint32_t preceding_calls,
        const SSurfaceBinding binding = {}) noexcept;
    //  At most one native call per step, with shared selection-wide accounting.
    [[nodiscard]] bool advance() noexcept;
    [[nodiscard]] bool finished() const noexcept { return m_phase == EPhase::done; }
    [[nodiscard]] const SDeviceFailure& failure() const noexcept { return m_failure; }
    [[nodiscard]] const SSurfaceEvidence& evidence() const noexcept { return m_evidence; }
private:
    enum class EPhase { empty, support, capabilities, formats_count, formats_fill, modes_count, modes_fill, done };
    bool fail(const EDeviceOutcome outcome, const char* const operation) noexcept;
    bool limit(const char* const operation, const std::uint64_t requested, const std::uint64_t allowed) noexcept;
    EPhase m_phase{};
    SDeviceLimits m_limits;
    SDeviceFailure m_failure;
    SSurfaceEvidence m_evidence;
    VkPhysicalDevice m_physical{};
    VkSurfaceKHR m_surface{};
    std::uint32_t m_queue{}, m_count{}, m_attempt{};
    bool m_supported{};
    PFN_vkGetPhysicalDeviceSurfaceSupportKHR m_support{};
    PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR m_capabilities{};
    PFN_vkGetPhysicalDeviceSurfaceFormatsKHR m_formats{};
    PFN_vkGetPhysicalDeviceSurfacePresentModesKHR m_modes{};
};

class CDevice final
{
public:
    CDevice() noexcept = default;
    CDevice(const CDevice&) = delete;
    CDevice& operator=(const CDevice&) = delete;
    ~CDevice() noexcept;
    [[nodiscard]] EDeviceOutcome create(const SAccess& instance, const SDevicePlan& plan, const std::uint64_t generation) noexcept;
    [[nodiscard]] bool retire() noexcept;
    [[nodiscard]] const SDeviceAccess& access() const noexcept { return m_access; }
    [[nodiscard]] const SDeviceFailure& failure() const noexcept { return m_failure; }
    [[nodiscard]] const SDevicePlan& plan() const noexcept { return m_plan; }
    [[nodiscard]] bool live() const noexcept { return m_access.device != VK_NULL_HANDLE; }
private:
    friend class CSessionOwner;
    friend class CComputeOwner;
    VkQueue queue(const std::uint32_t family) const noexcept
    {
        for (std::uint32_t i = 0u; i < m_access.enabled.queues.count; ++i)
        {
            if (m_access.enabled.queues.families[i] == family)
            {
                return m_queues[i];
            }
        }
        return VK_NULL_HANDLE;
    }
    SDeviceAccess m_access;
    SDevicePlan m_plan;
    SDeviceFailure m_failure;
    PFN_vkDestroyDevice m_destroy{};
    VkQueue m_queues[3]{}; // Rendering-only; never part of preparation access.
};

class CDeviceSelection final
{
public:
    [[nodiscard]] bool begin(const SAccess& access, const SSelectionView& view, const SDeviceRequest& request,
        const VkSurfaceKHR surface, const platform::windows::SWindowSnapshot& window, const SSurfaceBinding binding = {},
        const std::uint32_t previous_calls = 0u) noexcept;
    [[nodiscard]] bool advance() noexcept;
    std::uint32_t calls() const noexcept { return m_querying ? m_query.failure().calls : m_calls; }
    std::uint64_t revision() const noexcept { return m_binding.revision; }
    void stop_reads() noexcept { m_view = nullptr; m_access = nullptr; m_query = {}; }
    [[nodiscard]] bool reading() const noexcept { return m_view != nullptr; }
    [[nodiscard]] bool finished() const noexcept { return m_finished; }
    [[nodiscard]] const SDevicePlan& plan() const noexcept { return m_plan; }
    [[nodiscard]] const SDeviceFailure& failure() const noexcept { return m_failure; }
private:
    void finish() noexcept;
    const SAccess* m_access{};
    const SSelectionView* m_view{};
    SDeviceRequest m_request;
    platform::windows::SWindowSnapshot m_window;
    VkSurfaceKHR m_surface{};
    SSurfaceBinding m_binding;
    TPodVector<SDevicePlan> m_plans;
    EEligibility m_eligibility[64]{};
    CSurfaceQuery m_query;
    SDevicePlan m_plan;
    SDeviceFailure m_failure;
    SDeviceResult::SCandidate m_records[64];
    std::uint32_t m_record_count{};
    std::uint32_t m_index{}, m_calls{};
    bool m_querying{}, m_finished{};
public:
    [[nodiscard]] const SDeviceResult::SCandidate* records() const noexcept { return m_records; }
    [[nodiscard]] std::uint32_t record_count() const noexcept { return m_record_count; }
};

static_assert(sizeof(SDeviceRequest) == 96u);
static_assert(std::is_trivially_copyable_v<SDeviceRequest>);
static_assert(sizeof(SDeviceFailure) == 40u);
static_assert(sizeof(SDeviceResult::SCandidate) == 48u);
static_assert(sizeof(SDeviceResult) == 3352u);
static_assert(std::is_trivially_copyable_v<SDeviceResult>);
static_assert(sizeof(SDeviceAccess) == ((sizeof(void*) == 8u) ? 96u : 88u));
static_assert(sizeof(SSelectionView) == ((sizeof(void*) == 8u) ? 80u : 72u));

}   //  namespace rendering::vulkan
