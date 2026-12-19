
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    session_native.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    09 Dec 26
//
//  Controlled native operation outcomes, semaphore ownership and delayed cleanup.

#include "framework/system/system_ids.hpp"
#include "rendering/runtime/vulkan/session/vulkan_session.hpp"
#include "tests/vulkan_audit/session_controlled.hpp"
#include "tests/support/test_context.hpp"
#include "tests/environment/local_type_ids.hpp"
#include "tests/environment/test_paths.hpp"
#include "platform/path/native_path.hpp"
#include "platform/threading/awake_clock.hpp"
#include "platform/threading/wait_word.hpp"
#include <cstdio>
#include <cstring>

namespace session_tests
{

using namespace rendering::vulkan;
COverrunLog::COverrunLog(tests::TTestContext& test, const char* const name)
    : m_service{ TInstance<debug_system::CDebugServiceState>::create() },
      m_path{ test_environment::test_log_path(name) },
      m_direct{ test_environment::test_log_path((std::string(name) + "-direct").c_str()) }
{
    TEST_EXPECT(test, m_service.is_ready());
    if (!m_service.is_ready()) return;
    m_service->publish_configuration(0u);
    TEST_EXPECT(test, m_service->configure_log_paths(m_path.c_str(), m_direct.c_str()));
    TEST_EXPECT(test, m_service->open_logs());
    m_installed = debug_system::install_service(m_service.operator->());
    TEST_EXPECT(test, m_installed);
    TEST_EXPECT(test, m_service->start({ thread_ids::debug_service, "overrun_test" }));
}
COverrunLog::~COverrunLog() noexcept
{
    if (m_installed) (void)debug_system::uninstall_service(m_service.operator->());
    if (m_service.is_ready()) (void)m_service->stop();
}
void COverrunLog::expect(tests::TTestContext& test, const std::uint64_t session, const unsigned expected,
    const char* const marker_prefix)
{
    if (!m_service.is_ready()) return;
    TEST_EXPECT(test, debug_system::uninstall_service(m_service.operator->()));
    m_installed = false;
    TEST_EXPECT(test, m_service->stop());
    const std::string marker = std::string(marker_prefix ? marker_prefix :
        "Vulkan session step exceeded supplied budget session ") + std::to_string(session) + " step ";
    unsigned warnings{};
    for (const std::string& path : { m_path, m_direct })
    {
        const platform::path::NativePath native = platform::path::makeNativePath(path.c_str());
        std::FILE* input{};
#if MV_PLATFORM_WINDOWS
        (void)_wfopen_s(&input, native.data(), L"rb");
#else
        input = std::fopen(native.data(), "rb");
#endif
        TEST_EXPECT(test, (input != nullptr));
        std::string text;
        if (input)
        {
            char bytes[1024];
            std::size_t count{};
            while ((count = std::fread(bytes, 1u, sizeof(bytes), input)) != 0u) text.append(bytes, count);
            TEST_EXPECT(test, !std::ferror(input));
            (void)std::fclose(input);
        }
        std::size_t position{};
        while ((position = text.find(marker, position)) != std::string::npos)
        {
            ++warnings;
            position += marker.size();
        }
    }
    std::printf("%s overrun diagnostics identity %llu: %u warning(s), expected %u\n",
        marker_prefix ? "Compute" : "Session",
        static_cast<unsigned long long>(session), warnings, expected);
    TEST_EXPECT(test, (warnings == expected));
    m_service.reset();
}
static void delay(tests::TTestContext& test, const std::uint64_t milliseconds)
{
    std::atomic<std::uint32_t> held{};
    platform::threading::CWaitDeadline deadline;
    TEST_EXPECT(test, (deadline.set_after_milliseconds(milliseconds).code == platform::threading::EWaitError::none));
    const platform::threading::WaitResult waited = platform::threading::wait_until_equal(held, 1u, deadline);
    TEST_EXPECT(test, (waited.status == platform::threading::EWaitStatus::timed_out));
}
enum class EHandle { none, swapchain, pool, semaphore, fence, view, framebuffer };

struct SDriver
{
    tests::TTestContext* test{};
    EHandle kinds[128]{};
    bool pending[128]{}, signaled[128]{};
    unsigned next{ 1u }, live{}, calls{}, resolutions{}, draws{}, submits{}, presents{}, releases{}, resets{}, acquired{};
    unsigned fail_creation{}, creations{}, image_count{ 3u }, incomplete{}, timeouts{};
    unsigned null_creation{}, count_incomplete{};
    unsigned delay_status{}, delayed{};
    VkResult acquire_result{ VK_SUCCESS }, submit_result{ VK_SUCCESS }, present_result{ VK_SUCCESS }, release_result{ VK_SUCCESS };
    VkResult allocate_result{ VK_SUCCESS }, count_result{ VK_SUCCESS }, fill_result{ VK_SUCCESS },
        reset_pool_result{ VK_SUCCESS }, begin_result{ VK_SUCCESS }, end_result{ VK_SUCCESS },
        reset_result{ VK_SUCCESS }, cleanup_result{ VK_SUCCESS }, status_result{ VK_SUCCESS };
    bool hold_graphics{}, hold_present{}, hold_loss{}, graphics_done{}, cleanup{}, separate{}, out_of_range{}, cycle_images{};
    std::uintptr_t graphics_fence{}, present_fences[16]{}, acquire_semaphore{}, finished_semaphore{};
    std::uintptr_t fence_semaphores[128]{}, held_present_fence{};
    const char* missing{};
    PFN_vkGetDeviceProcAddr fallback{};
    std::uint32_t width{ 640u }, height{ 480u };
    bool integrated{};
    std::uintptr_t submitted_queue{}, presented_queue{};
};
static SDriver* driver{};

template<typename Handle> static std::uintptr_t id(const Handle handle) noexcept
{
    if constexpr (std::is_pointer_v<Handle>)
    {
        return reinterpret_cast<std::uintptr_t>(handle);
    }
    else return static_cast<std::uintptr_t>(handle);
}
template<typename Handle> static Handle handle(const std::uintptr_t value) noexcept
{
    if constexpr (std::is_pointer_v<Handle>)
    {
        return reinterpret_cast<Handle>(value);
    }
    else return static_cast<Handle>(value);
}
template<typename Handle> static VkResult create(const EHandle kind, Handle* const output)
{
    ++driver->calls;
    if (++driver->creations == driver->fail_creation)
    {
        return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    }
    if (driver->creations == driver->null_creation)
    {
        return VK_SUCCESS;
    }
    unsigned identity = 1u;
    while ((identity < 128u) && (driver->kinds[identity] != EHandle::none)) ++identity;
    TEST_EXPECT(*driver->test, (identity < 128u));
    driver->kinds[identity] = kind;
    *output = handle<Handle>(identity);
    ++driver->live;
    return VK_SUCCESS;
}
template<typename Handle> static void destroy(const EHandle kind, const Handle object)
{
    ++driver->calls;
    const std::uintptr_t identity = id(object);
    TEST_EXPECT(*driver->test, ((identity < 128u) && (driver->kinds[identity] == kind) && !driver->pending[identity]));
    driver->kinds[identity] = EHandle::none;
    --driver->live;
}
static VKAPI_ATTR VkResult VKAPI_CALL swapchain(const VkDevice, const VkSwapchainCreateInfoKHR* const info,
    const VkAllocationCallbacks* const, VkSwapchainKHR* const output)
{
    TEST_EXPECT(*driver->test, (!info->oldSwapchain && (info->presentMode == VK_PRESENT_MODE_FIFO_KHR) &&
        (info->imageUsage == VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) && (info->imageArrayLayers == 1u) && info->clipped));
    if (driver->integrated)
    {
        driver->width = info->imageExtent.width;
        driver->height = info->imageExtent.height;
    }
    else TEST_EXPECT(*driver->test, (info->imageSharingMode == (driver->separate ? VK_SHARING_MODE_CONCURRENT : VK_SHARING_MODE_EXCLUSIVE)));
    return create(EHandle::swapchain, output);
}
static VKAPI_ATTR void VKAPI_CALL destroy_swapchain(const VkDevice, const VkSwapchainKHR object, const VkAllocationCallbacks* const)
{
    TEST_EXPECT(*driver->test, (driver->acquired == 0u));
    destroy(EHandle::swapchain, object);
}
static VKAPI_ATTR VkResult VKAPI_CALL images(const VkDevice, const VkSwapchainKHR, std::uint32_t* const count, VkImage* const output)
{
    ++driver->calls;
    if (output)
    {
        if (driver->fill_result != VK_SUCCESS)
        {
            return driver->fill_result;
        }
        for (unsigned i = 0u; i < *count; ++i) output[i] = handle<VkImage>(1000u + i);
        if (driver->incomplete)
        {
            --driver->incomplete;
            return VK_INCOMPLETE;
        }
    }
    else if (driver->count_incomplete)
    {
        --driver->count_incomplete;
        return VK_INCOMPLETE;
    }
    *count = driver->image_count;
    if (!output) return driver->count_result;
    return VK_SUCCESS;
}
static VKAPI_ATTR VkResult VKAPI_CALL pool(const VkDevice, const VkCommandPoolCreateInfo* const info,
    const VkAllocationCallbacks* const, VkCommandPool* const output)
{
    if (!driver->integrated) TEST_EXPECT(*driver->test, (info->queueFamilyIndex == 2u));
    return create(EHandle::pool, output);
}
static VKAPI_ATTR void VKAPI_CALL destroy_pool(const VkDevice, const VkCommandPool object, const VkAllocationCallbacks* const)
{
    TEST_EXPECT(*driver->test, (!driver->graphics_fence || !driver->pending[driver->graphics_fence]));
    destroy(EHandle::pool, object);
}
static VKAPI_ATTR VkResult VKAPI_CALL allocate(const VkDevice, const VkCommandBufferAllocateInfo* const info, VkCommandBuffer* const output)
{
    ++driver->calls;
    TEST_EXPECT(*driver->test, ((info->commandBufferCount == 1u) && (info->level == VK_COMMAND_BUFFER_LEVEL_PRIMARY)));
    if (driver->allocate_result != VK_SUCCESS)
    {
        return driver->allocate_result;
    }
    *output = handle<VkCommandBuffer>(500u);
    return VK_SUCCESS;
}
static VKAPI_ATTR VkResult VKAPI_CALL reset_pool(const VkDevice, const VkCommandPool, const VkCommandPoolResetFlags)
{
    ++driver->calls;
    TEST_EXPECT(*driver->test, (!driver->graphics_fence || !driver->pending[driver->graphics_fence]));
    return driver->reset_pool_result;
}
static VKAPI_ATTR VkResult VKAPI_CALL semaphore(const VkDevice, const VkSemaphoreCreateInfo* const, const VkAllocationCallbacks* const, VkSemaphore* const output)
{
    return create(EHandle::semaphore, output);
}
static VKAPI_ATTR void VKAPI_CALL destroy_semaphore(const VkDevice, const VkSemaphore object, const VkAllocationCallbacks* const)
{
    destroy(EHandle::semaphore, object);
}
static VKAPI_ATTR VkResult VKAPI_CALL fence(const VkDevice, const VkFenceCreateInfo* const info, const VkAllocationCallbacks* const, VkFence* const output)
{
    TEST_EXPECT(*driver->test, !info->flags);
    return create(EHandle::fence, output);
}
static VKAPI_ATTR void VKAPI_CALL destroy_fence(const VkDevice, const VkFence object, const VkAllocationCallbacks* const)
{
    destroy(EHandle::fence, object);
}
static VKAPI_ATTR VkResult VKAPI_CALL reset_fences(const VkDevice, const std::uint32_t count, const VkFence* const fences)
{
    ++driver->calls;
    ++driver->resets;
    TEST_EXPECT(*driver->test, (count == 1u));
    TEST_EXPECT(*driver->test, !driver->pending[id(*fences)]);
    const VkResult result = driver->reset_result;
    driver->reset_result = VK_SUCCESS;
    driver->signaled[id(*fences)] = false;
    return result;
}
static VKAPI_ATTR VkResult VKAPI_CALL fence_status(const VkDevice, const VkFence fence)
{
    ++driver->calls;
    if (driver->delay_status)
    {
        --driver->delay_status;
        ++driver->delayed;
        delay(*driver->test, 10u);
    }
    const std::uintptr_t identity = id(fence);
    TEST_EXPECT(*driver->test, (driver->pending[identity] || driver->signaled[identity]));
    const bool graphics = identity == driver->graphics_fence;
    if ((graphics && driver->hold_graphics) || (!graphics && (driver->hold_present ||
        (identity == driver->held_present_fence) || !driver->graphics_done)))
    {
        return VK_NOT_READY;
    }
    driver->pending[identity] = false;
    driver->signaled[identity] = true;
    if (graphics)
    {
        driver->graphics_done = true;
        driver->pending[driver->acquire_semaphore] = false;
    }
    else driver->pending[driver->fence_semaphores[identity]] = false;
    return driver->status_result;
}
static VKAPI_ATTR VkResult VKAPI_CALL view(const VkDevice, const VkImageViewCreateInfo* const info,
    const VkAllocationCallbacks* const, VkImageView* const output)
{
    TEST_EXPECT(*driver->test, ((info->viewType == VK_IMAGE_VIEW_TYPE_2D) && (info->subresourceRange.aspectMask == VK_IMAGE_ASPECT_COLOR_BIT)));
    return create(EHandle::view, output);
}
static VKAPI_ATTR void VKAPI_CALL destroy_view(const VkDevice, const VkImageView object, const VkAllocationCallbacks* const) { destroy(EHandle::view, object); }
static VKAPI_ATTR VkResult VKAPI_CALL framebuffer(const VkDevice, const VkFramebufferCreateInfo* const info,
    const VkAllocationCallbacks* const, VkFramebuffer* const output)
{
    TEST_EXPECT(*driver->test, ((info->width == driver->width) && (info->height == driver->height) && (info->attachmentCount == 1u) && (info->layers == 1u)));
    return create(EHandle::framebuffer, output);
}
static VKAPI_ATTR void VKAPI_CALL destroy_framebuffer(const VkDevice, const VkFramebuffer object, const VkAllocationCallbacks* const) { destroy(EHandle::framebuffer, object); }
static VKAPI_ATTR VkResult VKAPI_CALL acquire(const VkDevice, const VkSwapchainKHR, const std::uint64_t timeout,
    const VkSemaphore semaphore, const VkFence fence, std::uint32_t* const index)
{
    ++driver->calls;
    TEST_EXPECT(*driver->test, (!timeout && !fence && !driver->acquired && !driver->pending[id(semaphore)]));
    if (driver->timeouts)
    {
        --driver->timeouts;
        return (driver->timeouts & 1u) ? VK_TIMEOUT : VK_NOT_READY;
    }
    const VkResult result = driver->acquire_result;
    if ((result == VK_SUCCESS) || (result == VK_SUBOPTIMAL_KHR))
    {
        ++driver->acquired;
        driver->acquire_semaphore = id(semaphore);
        driver->pending[id(semaphore)] = true;
        *index = driver->out_of_range ? 16u : (driver->cycle_images ? (driver->presents & 15u) : 0u);
    }
    return result;
}
static VKAPI_ATTR VkResult VKAPI_CALL begin(const VkCommandBuffer, const VkCommandBufferBeginInfo* const info)
{
    ++driver->calls;
    TEST_EXPECT(*driver->test, (info->flags == VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT));
    return driver->begin_result;
}
static VKAPI_ATTR VkResult VKAPI_CALL end(const VkCommandBuffer) { ++driver->calls; return driver->end_result; }
static VKAPI_ATTR void VKAPI_CALL begin_pass(const VkCommandBuffer, const VkRenderPassBeginInfo* const info, const VkSubpassContents)
{
    ++driver->calls;
    TEST_EXPECT(*driver->test, ((info->clearValueCount == 1u) && (info->pClearValues->color.float32[3] == 1.0f)));
}
static VKAPI_ATTR void VKAPI_CALL end_pass(const VkCommandBuffer) { ++driver->calls; }
static VKAPI_ATTR void VKAPI_CALL viewport(const VkCommandBuffer, const std::uint32_t first, const std::uint32_t count, const VkViewport* const value)
{
    ++driver->calls;
    TEST_EXPECT(*driver->test, (!first && (count == 1u) && (value->width == static_cast<float>(driver->width)) &&
        (value->height == static_cast<float>(driver->height))));
}
static VKAPI_ATTR void VKAPI_CALL scissor(const VkCommandBuffer, const std::uint32_t, const std::uint32_t, const VkRect2D* const) { ++driver->calls; }
static VKAPI_ATTR void VKAPI_CALL bind(const VkCommandBuffer, const VkPipelineBindPoint, const VkPipeline) { ++driver->calls; }
static VKAPI_ATTR void VKAPI_CALL draw(const VkCommandBuffer, const std::uint32_t vertices, const std::uint32_t instances,
    const std::uint32_t first_vertex, const std::uint32_t first_instance)
{
    ++driver->calls;
    ++driver->draws;
    TEST_EXPECT(*driver->test, ((vertices == 3u) && (instances == 1u) && !first_vertex && !first_instance));
}
static VKAPI_ATTR void VKAPI_CALL barrier(const VkCommandBuffer, const VkPipelineStageFlags source, const VkPipelineStageFlags destination,
    const VkDependencyFlags, const std::uint32_t memory_count, const VkMemoryBarrier* const, const std::uint32_t buffer_count,
    const VkBufferMemoryBarrier* const, const std::uint32_t image_count, const VkImageMemoryBarrier* const image)
{
    ++driver->calls;
    TEST_EXPECT(*driver->test, ((source == VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT) &&
        (destination == VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT) && !memory_count && !buffer_count && (image_count == 1u) &&
        (image->srcAccessMask == VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT) && !image->dstAccessMask &&
        (image->oldLayout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL) && (image->newLayout == VK_IMAGE_LAYOUT_PRESENT_SRC_KHR) &&
        (image->srcQueueFamilyIndex == VK_QUEUE_FAMILY_IGNORED) && (image->dstQueueFamilyIndex == VK_QUEUE_FAMILY_IGNORED)));
}
static VKAPI_ATTR VkResult VKAPI_CALL submit(const VkQueue queue, const std::uint32_t count, const VkSubmitInfo* const info, const VkFence fence)
{
    ++driver->calls;
    driver->submitted_queue = id(queue);
    TEST_EXPECT(*driver->test, ((count == 1u) && (info->waitSemaphoreCount == 1u) &&
        (info->pWaitDstStageMask[0] == VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT) && driver->acquired));
    TEST_EXPECT(*driver->test, !driver->pending[id(fence)]);
    const bool cleanup = !info->commandBufferCount;
    const VkResult result = cleanup ? driver->cleanup_result : driver->submit_result;
    if (cleanup) driver->cleanup_result = VK_SUCCESS;
    if ((result == VK_SUCCESS) || (result == VK_ERROR_DEVICE_LOST))
    {
        ++driver->submits;
        driver->graphics_fence = id(fence);
        driver->pending[id(fence)] = true;
        driver->graphics_done = false;
        driver->cleanup = cleanup;
        if (!cleanup)
        {
            TEST_EXPECT(*driver->test, ((info->commandBufferCount == 1u) && (info->signalSemaphoreCount == 1u)));
            driver->finished_semaphore = id(info->pSignalSemaphores[0]);
        }
    }
    return result;
}
static VKAPI_ATTR VkResult VKAPI_CALL present(const VkQueue queue, const VkPresentInfoKHR* const info)
{
    ++driver->calls;
    driver->presented_queue = id(queue);
    ++driver->presents;
    TEST_EXPECT(*driver->test, ((info->waitSemaphoreCount == 1u) && (info->swapchainCount == 1u) && driver->acquired));
    const auto* const release = static_cast<const VkSwapchainPresentFenceInfoKHR*>(info->pNext);
    TEST_EXPECT(*driver->test, (release && (release->swapchainCount == 1u)));
    const VkResult result = driver->present_result;
    if (driver->hold_loss && (result == VK_ERROR_SURFACE_LOST_KHR)) driver->hold_present = true;
    if ((result == VK_SUCCESS) || (result == VK_SUBOPTIMAL_KHR) || (result == VK_ERROR_OUT_OF_DATE_KHR) ||
        (result == VK_ERROR_SURFACE_LOST_KHR) || (result == VK_ERROR_DEVICE_LOST))
    {
        driver->pending[id(*release->pFences)] = true;
        driver->present_fences[*info->pImageIndices] = id(*release->pFences);
        driver->fence_semaphores[id(*release->pFences)] = id(*info->pWaitSemaphores);
        driver->pending[id(*info->pWaitSemaphores)] = true;
        --driver->acquired;
    }
    return result;
}
static VKAPI_ATTR VkResult VKAPI_CALL release(const VkDevice, const VkReleaseSwapchainImagesInfoKHR* const info)
{
    ++driver->calls;
    ++driver->releases;
    TEST_EXPECT(*driver->test, (driver->graphics_done && driver->acquired && (info->imageIndexCount == 1u)));
    if ((driver->release_result == VK_SUCCESS) || (driver->release_result == VK_ERROR_SURFACE_LOST_KHR)) --driver->acquired;
    return driver->release_result;
}
static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL resolve(const VkDevice, const char* const name)
{
    ++driver->resolutions;
    if (driver->missing && !std::strcmp(driver->missing, name))
    {
        return nullptr;
    }
#define MV_SESSION_TEST_ENTRY(native, function) if (!std::strcmp(name, #native)) return reinterpret_cast<PFN_vkVoidFunction>(&function)
    MV_SESSION_TEST_ENTRY(vkCreateSwapchainKHR, swapchain);
    MV_SESSION_TEST_ENTRY(vkDestroySwapchainKHR, destroy_swapchain);
    MV_SESSION_TEST_ENTRY(vkGetSwapchainImagesKHR, images);
    MV_SESSION_TEST_ENTRY(vkCreateCommandPool, pool);
    MV_SESSION_TEST_ENTRY(vkDestroyCommandPool, destroy_pool);
    MV_SESSION_TEST_ENTRY(vkAllocateCommandBuffers, allocate);
    MV_SESSION_TEST_ENTRY(vkResetCommandPool, reset_pool);
    MV_SESSION_TEST_ENTRY(vkCreateSemaphore, semaphore);
    MV_SESSION_TEST_ENTRY(vkDestroySemaphore, destroy_semaphore);
    MV_SESSION_TEST_ENTRY(vkCreateFence, fence);
    MV_SESSION_TEST_ENTRY(vkDestroyFence, destroy_fence);
    MV_SESSION_TEST_ENTRY(vkGetFenceStatus, fence_status);
    MV_SESSION_TEST_ENTRY(vkResetFences, reset_fences);
    MV_SESSION_TEST_ENTRY(vkCreateImageView, view);
    MV_SESSION_TEST_ENTRY(vkDestroyImageView, destroy_view);
    MV_SESSION_TEST_ENTRY(vkCreateFramebuffer, framebuffer);
    MV_SESSION_TEST_ENTRY(vkDestroyFramebuffer, destroy_framebuffer);
    MV_SESSION_TEST_ENTRY(vkAcquireNextImageKHR, acquire);
    MV_SESSION_TEST_ENTRY(vkBeginCommandBuffer, begin);
    MV_SESSION_TEST_ENTRY(vkEndCommandBuffer, end);
    MV_SESSION_TEST_ENTRY(vkCmdBeginRenderPass, begin_pass);
    MV_SESSION_TEST_ENTRY(vkCmdEndRenderPass, end_pass);
    MV_SESSION_TEST_ENTRY(vkCmdSetViewport, viewport);
    MV_SESSION_TEST_ENTRY(vkCmdSetScissor, scissor);
    MV_SESSION_TEST_ENTRY(vkCmdBindPipeline, bind);
    MV_SESSION_TEST_ENTRY(vkCmdDraw, draw);
    MV_SESSION_TEST_ENTRY(vkCmdPipelineBarrier, barrier);
    MV_SESSION_TEST_ENTRY(vkQueueSubmit, submit);
    MV_SESSION_TEST_ENTRY(vkQueuePresentKHR, present);
    MV_SESSION_TEST_ENTRY(vkReleaseSwapchainImagesKHR, release);
    MV_SESSION_TEST_ENTRY(vkReleaseSwapchainImagesEXT, release);
#undef MV_SESSION_TEST_ENTRY
    return driver->fallback ? driver->fallback(VK_NULL_HANDLE, name) : nullptr;
}

static SDriver integrated_driver;

PFN_vkGetDeviceProcAddr controlled_native(tests::TTestContext& test, const PFN_vkGetDeviceProcAddr fallback) noexcept
{
    integrated_driver = {};
    integrated_driver.test = &test;
    integrated_driver.fallback = fallback;
    integrated_driver.integrated = true;
    driver = &integrated_driver;
    return &resolve;
}

void control(const unsigned action) noexcept
{
    switch (action)
    {
        case 1u:
        {
            driver->hold_graphics = true;
            break;
        }
        case 2u:
        {
            driver->hold_present = true;
            break;
        }
        case 3u:
        {
            driver->hold_graphics = driver->hold_present = false;
            break;
        }
        case 4u:
        {
            driver->acquire_result = VK_SUBOPTIMAL_KHR;
            break;
        }
        case 5u:
        {
            driver->acquire_result = VK_ERROR_OUT_OF_DATE_KHR;
            break;
        }
        case 6u:
        {
            driver->present_result = VK_ERROR_OUT_OF_DATE_KHR;
            break;
        }
        case 7u:
        {
            driver->acquire_result = driver->present_result = VK_SUCCESS;
            break;
        }
        case 8u:
        {
            driver->present_result = VK_ERROR_SURFACE_LOST_KHR;
            break;
        }
        case 9u:
        {
            driver->submit_result = VK_ERROR_DEVICE_LOST;
            break;
        }
        case 10u:
        {
            driver->present_result = VK_ERROR_UNKNOWN;
            break;
        }
        case 11u:
        {
            driver->fail_creation = driver->creations + 1u;
            break;
        }
        case 12u:
        {
            driver->missing = "vkReleaseSwapchainImagesKHR";
            break;
        }
        case 13u:
        {
            driver->hold_graphics = false;
            break;
        }
        case 14u:
        {
            driver->hold_present = false;
            break;
        }
        case 15u:
        {
            driver->delay_status = 1u;
            break;
        }
        case 16u:
        {
            driver->present_result = VK_SUBOPTIMAL_KHR;
            break;
        }
        case 17u:
        {
            driver->present_result = VK_ERROR_SURFACE_LOST_KHR;
            driver->hold_loss = true;
            break;
        }
    }
}
unsigned live() noexcept { return driver->live; }
unsigned calls() noexcept { return driver->calls; }
unsigned presents() noexcept { return driver->presents; }
unsigned submits() noexcept { return driver->submits; }
unsigned draws() noexcept { return driver->draws; }
unsigned delayed_calls() noexcept { return driver->delayed; }
bool mapped_queues(const std::uintptr_t graphics, const std::uintptr_t present) noexcept
{
    return (driver->submitted_queue == graphics) && (driver->presented_queue == present);
}

static SSessionSetup setup(const bool ext, const bool separate)
{
    SSessionSetup value;
    value.access.device = handle<VkDevice>(100u);
    value.access.resolve = &resolve;
    value.access.enabled.api = VK_API_VERSION_1_1;
    value.access.enabled.maintenance = ext ? EMaintenance::ext : EMaintenance::khr;
    value.access.enabled.swapchain_maintenance = 1u;
    value.surface = handle<VkSurfaceKHR>(101u);
    value.graphics = handle<VkQueue>(102u);
    value.present = handle<VkQueue>(separate ? 103u : 102u);
    value.queues.graphics = 2u;
    value.queues.present = separate ? 3u : 2u;
    value.configuration.extent = { 640u, 480u };
    value.configuration.images = 3u;
    value.configuration.format = { VK_FORMAT_B8G8R8A8_SRGB, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR };
    value.pipeline = handle<VkPipeline>(104u);
    value.render_pass = handle<VkRenderPass>(105u);
    return value;
}

SSessionSetup retained_setup(tests::TTestContext& test, const SDeviceAccess& access) noexcept
{
    SSessionSetup value = setup(false, false);
    value.access.device = access.device;
    value.access.instance = access.instance;
    value.access.generation = access.generation;
    value.access.resolve = controlled_native(test, access.resolve);
    control(10u);
    return value;
}

void native_cases(tests::TTestContext& test)
{
    // Invalid actual native prerequisites cannot reach even a dispatch lookup.
    for (unsigned variant = 0u; variant < 13u; ++variant)
    {
        SDriver current;
        current.test = &test;
        driver = &current;
        SSessionSetup configuration = setup(false, false);
        switch (variant)
        {
            case 0u:
            {
                configuration.access.device = VK_NULL_HANDLE;
                break;
            }
            case 1u:
            {
                configuration.access.resolve = nullptr;
                break;
            }
            case 2u:
            {
                configuration.access.enabled.api = VK_API_VERSION_1_0;
                break;
            }
            case 3u:
            {
                configuration.access.enabled.swapchain_maintenance = 0u;
                break;
            }
            case 4u:
            {
                configuration.access.enabled.maintenance = EMaintenance::none;
                break;
            }
            case 5u:
            {
                configuration.surface = VK_NULL_HANDLE;
                break;
            }
            case 6u:
            {
                configuration.graphics = VK_NULL_HANDLE;
                break;
            }
            case 7u:
            {
                configuration.present = VK_NULL_HANDLE;
                break;
            }
            case 8u:
            {
                configuration.pipeline = VK_NULL_HANDLE;
                break;
            }
            case 9u:
            {
                configuration.render_pass = VK_NULL_HANDLE;
                break;
            }
            case 10u:
            {
                configuration.configuration.extent.width = 0u;
                break;
            }
            case 11u:
            {
                configuration.configuration.images = 0u;
                break;
            }
            case 12u:
            {
                configuration.configuration.images = 17u;
                break;
            }
        }
        CSessionNative session;
        SSessionResult result;
        TEST_EXPECT(test, (!session.begin(configuration, result) && !session.pending() && !current.calls && !current.resolutions));
    }
    for (unsigned scenario = 0u; scenario < 64u; ++scenario)
    {
        SDriver current;
        current.test = &test;
        driver = &current;
        SSessionSetup configuration = setup((scenario & 1u) != 0u, (scenario & 2u) != 0u);
        current.separate = (scenario & 2u) != 0u;
        if (scenario < 16u) current.fail_creation = scenario;
        if (scenario == 16u) current.timeouts = 4u;
        if (scenario == 17u) current.acquire_result = VK_ERROR_OUT_OF_DATE_KHR;
        if (scenario == 18u) current.acquire_result = VK_SUBOPTIMAL_KHR;
        if (scenario == 19u) current.submit_result = VK_ERROR_OUT_OF_HOST_MEMORY;
        if (scenario == 20u) current.present_result = VK_ERROR_OUT_OF_DEVICE_MEMORY;
        if (scenario == 21u) current.present_result = VK_ERROR_OUT_OF_DATE_KHR;
        if (scenario == 22u) current.present_result = VK_ERROR_SURFACE_LOST_KHR;
        if (scenario == 23u) current.out_of_range = true;
        if (scenario == 24u) current.present_result = VK_ERROR_UNKNOWN;
        if (scenario == 25u) current.image_count = 17u;
        if (scenario == 26u) current.incomplete = 3u;
        if (scenario == 27u) current.hold_graphics = true;
        if (scenario == 28u) current.hold_present = true;
        if (scenario == 29u) current.missing = "vkCmdPipelineBarrier";
        if (scenario == 30u) current.submit_result = VK_ERROR_OUT_OF_DEVICE_MEMORY;
        if (scenario == 31u) current.release_result = VK_ERROR_SURFACE_LOST_KHR;
        if (scenario == 32u) current.allocate_result = VK_ERROR_OUT_OF_HOST_MEMORY;
        if (scenario == 33u)
        {
            current.count_result = VK_ERROR_OUT_OF_DEVICE_MEMORY;
            current.image_count = UINT32_MAX;
        }
        if (scenario == 34u) current.fill_result = VK_ERROR_OUT_OF_DEVICE_MEMORY;
        if (scenario == 35u) current.count_incomplete = 3u;
        if (scenario == 36u) current.reset_pool_result = VK_ERROR_OUT_OF_HOST_MEMORY;
        if (scenario == 37u) current.begin_result = VK_ERROR_OUT_OF_HOST_MEMORY;
        if (scenario == 38u) current.end_result = VK_ERROR_OUT_OF_DEVICE_MEMORY;
        if (scenario == 39u) current.reset_result = VK_ERROR_OUT_OF_HOST_MEMORY;
        if (scenario == 40u) current.present_result = VK_ERROR_OUT_OF_HOST_MEMORY;
        if (scenario == 41u) current.acquire_result = VK_ERROR_OUT_OF_HOST_MEMORY;
        if (scenario == 42u) current.acquire_result = VK_ERROR_OUT_OF_DEVICE_MEMORY;
        if (scenario == 43u) current.acquire_result = VK_ERROR_SURFACE_LOST_KHR;
        if (scenario == 44u) current.submit_result = current.status_result = VK_ERROR_DEVICE_LOST;
        if (scenario == 45u) current.present_result = current.status_result = VK_ERROR_DEVICE_LOST;
        if (scenario == 46u) current.acquire_result = VK_ERROR_DEVICE_LOST;
        if (scenario == 47u) current.cleanup_result = VK_ERROR_OUT_OF_DEVICE_MEMORY;
        if (scenario == 48u) current.cleanup_result = current.status_result = VK_ERROR_DEVICE_LOST;
        if (scenario == 49u) current.release_result = VK_ERROR_DEVICE_LOST;
        if (scenario == 50u) current.present_result = VK_ERROR_VALIDATION_FAILED_EXT;
        if (scenario == 51u) current.null_creation = 1u;
        if (scenario == 52u) current.null_creation = 10u;
        if (scenario == 53u) current.status_result = VK_ERROR_UNKNOWN;
        if (scenario == 54u) current.reset_result = VK_ERROR_DEVICE_LOST;
        if (scenario == 55u) current.release_result = VK_ERROR_UNKNOWN;
        if (scenario == 60u) current.submit_result = VK_ERROR_DEVICE_LOST;
        if (scenario == 61u) current.cleanup_result = VK_ERROR_DEVICE_LOST;
        if (scenario == 62u) current.present_result = VK_ERROR_DEVICE_LOST;
        if (scenario == 63u)
        {
            current.submit_result = VK_ERROR_DEVICE_LOST;
            current.release_result = VK_ERROR_SURFACE_LOST_KHR;
        }
        CSessionNative session;
        SSessionResult result;
        result.session = scenario + 1u;
        if (scenario == 56u) result.acquired = UINT64_MAX;
        const bool began = session.begin(configuration, result);
        TEST_EXPECT(test, began);
        if (scenario == 59u)
        {
            bool immediate{};
            TEST_EXPECT(test, (session.progress(1u, true, immediate, 1u) && immediate && !current.calls));
        }
        bool held_checked{};
        for (std::uint64_t step = 1u; (step < 3000u) && session.pending() && !session.retained(); ++step)
        {
            const unsigned calls = current.calls + current.resolutions;
            bool immediate{};
            if ((result.accepted_presents >= 3u) || (((scenario == 27u) || (scenario == 28u)) && current.presents) ||
                (((scenario == 31u) || ((scenario >= 47u) && (scenario <= 49u)) || (scenario == 54u) ||
                    (scenario == 55u) || (scenario == 61u)) && current.acquired) || ((scenario == 58u) && current.resets)) session.close();
            TEST_EXPECT(test, session.progress((step * 100000u), (scenario != 57u) || !current.acquired, immediate));
            TEST_EXPECT(test, (((current.calls + current.resolutions) - calls) <= 7u));
            if (((scenario == 27u) || (scenario == 28u)) && current.presents && (step > 500u) && !held_checked)
            {
                TEST_EXPECT(test, (session.pending() && (current.live == 16u)));
                current.hold_graphics = current.hold_present = false;
                held_checked = true;
            }
        }
        if ((scenario == 23u) || (scenario == 24u) || ((scenario >= 49u) && (scenario <= 55u)))
        {
            TEST_EXPECT(test, (session.retained() && session.pending()));
        }
        else TEST_EXPECT(test, (!session.pending() && !current.live));
        if ((scenario == 19u) || (scenario == 30u)) TEST_EXPECT(test, (current.cleanup && (current.releases == 1u)));
        if ((scenario == 21u) || (scenario == 22u)) TEST_EXPECT(test, ((result.presentation_released == 1u) && !current.releases));
        if ((scenario == 27u) || (scenario == 28u)) TEST_EXPECT(test, held_checked);
        if (scenario == 29u) TEST_EXPECT(test, (!current.calls && (result.outcome == ESessionOutcome::missing_entry)));
        if ((scenario >= 44u) && (scenario <= 46u)) TEST_EXPECT(test, (result.outcome == ESessionOutcome::device_lost));
        if (scenario == 56u) TEST_EXPECT(test, ((result.outcome == ESessionOutcome::exhausted) && !current.submits));
        TEST_EXPECT(test, (result.graphics_completed <= result.submitted));
        if (scenario == 63u) TEST_EXPECT(test, (result.outcome == ESessionOutcome::device_lost));
    }
    // Missing dispatch is resolved before native creation, one lookup per turn.
    static constexpr const char* entries[]{
        "vkCreateSwapchainKHR",
        "vkDestroySwapchainKHR",
        "vkGetSwapchainImagesKHR",
        "vkCreateCommandPool",
        "vkDestroyCommandPool",
        "vkAllocateCommandBuffers",
        "vkResetCommandPool",
        "vkCreateSemaphore",
        "vkDestroySemaphore",
        "vkCreateFence",
        "vkDestroyFence",
        "vkGetFenceStatus",
        "vkResetFences",
        "vkCreateImageView",
        "vkDestroyImageView",
        "vkCreateFramebuffer",
        "vkDestroyFramebuffer",
        "vkAcquireNextImageKHR",
        "vkBeginCommandBuffer",
        "vkEndCommandBuffer",
        "vkCmdBeginRenderPass",
        "vkCmdEndRenderPass",
        "vkCmdSetViewport",
        "vkCmdSetScissor",
        "vkCmdBindPipeline",
        "vkCmdDraw",
        "vkCmdPipelineBarrier",
        "vkQueueSubmit",
        "vkQueuePresentKHR",
        "vkReleaseSwapchainImagesKHR",
        "vkReleaseSwapchainImagesEXT",
    };
    for (const char* const missing : entries)
    {
        SDriver current;
        current.test = &test;
        current.missing = missing;
        driver = &current;
        CSessionNative session;
        SSessionResult result;
        TEST_EXPECT(test, session.begin(setup(std::strstr(missing, "EXT") != nullptr, false), result));
        for (unsigned step = 1u; session.pending() && (step < 128u); ++step)
        {
            const unsigned before = current.calls + current.resolutions;
            bool immediate{};
            TEST_EXPECT(test, session.progress((static_cast<std::uint64_t>(step) * 1000000u), true, immediate));
            TEST_EXPECT(test, (((current.calls + current.resolutions) - before) <= 7u));
        }
        TEST_EXPECT(test, (!session.pending() && !current.calls && !current.live && (result.outcome == ESessionOutcome::missing_entry)));
    }
    for (const bool presentation : { false, true })
    {
        SDriver current;
        current.test = &test;
        current.hold_graphics = !presentation;
        current.hold_present = presentation;
        driver = &current;
        CSessionNative session;
        SSessionResult result;
        result.instance = result.device = result.session = result.resource = result.swapchain_generation = 1u;
        TEST_EXPECT(test, session.begin(setup(false, false), result));
        std::uint64_t now = 1u;
        for (unsigned step = 0u; !current.presents && (step < 128u); ++step)
        {
            bool immediate{};
            TEST_EXPECT(test, session.progress(now, true, immediate));
            now += 1000000u;
        }
        TEST_EXPECT(test, (current.presents == 1u));
        session.close();
        for (unsigned step = 0u; step < 8u; ++step)
        {
            bool immediate{};
            TEST_EXPECT(test, session.progress(now, false, immediate));
            if (session.next_wake(now) == 1000000u) break;
        }
        TEST_EXPECT(test, (session.next_wake(now) == 1000000u));
        const unsigned calls = current.calls;
        for (std::uint64_t ingress = 1000u; ingress < 1000000u; ingress += 1000u)
        {
            bool immediate{};
            TEST_EXPECT(test, (session.progress((now + ingress), false, immediate) && !immediate));
            TEST_EXPECT(test, ((session.next_wake(now + ingress) == (1000000u - ingress)) && (current.calls == calls)));
        }
        now += 1000000u;
        bool immediate{};
        TEST_EXPECT(test, (session.progress(now, false, immediate) && !immediate && (current.calls == (calls + 1u))));
        now += 6000000000u;
        TEST_EXPECT(test, (session.progress(now, false, immediate) && !immediate && session.pending() && (current.live == 16u)));
        TEST_EXPECT(test, ((current.presents == 1u) && (current.submits == 1u)));
        current.hold_graphics = current.hold_present = false;
        for (unsigned step = 0u; session.pending() && (step < 128u); ++step)
        {
            now += 1000000u;
            immediate = false;
            TEST_EXPECT(test, session.progress(now, false, immediate));
        }
        TEST_EXPECT(test, (!session.pending() && !current.live));
    }
    {
        // All sixteen actual images may retain distinct presentation proofs.
        // Pause without closing; an unresolved first image must not starve the
        // remaining fifteen, and unrelated ingress must not advance polling.
        SDriver current;
        current.test = &test;
        current.image_count = 16u;
        current.cycle_images = current.hold_present = true;
        driver = &current;
        CSessionNative session;
        SSessionResult result;
        TEST_EXPECT(test, session.begin(setup(false, false), result));
        std::uint64_t now = 1u;
        for (unsigned step = 0u; (current.presents < 16u) && (step < 2000u); ++step)
        {
            bool immediate{};
            const unsigned before = current.calls;
            TEST_EXPECT(test, session.progress(now, true, immediate));
            TEST_EXPECT(test, ((current.calls - before) <= 7u));
            now += 1000000u;
        }
        TEST_EXPECT(test, ((current.presents == 16u) && !result.presentation_released));
        current.hold_present = false;
        current.held_present_fence = current.present_fences[0];
        for (unsigned step = 0u; step < 40u; ++step)
        {
            bool immediate{};
            const unsigned before = current.calls;
            TEST_EXPECT(test, (session.progress(now, false, immediate) && !immediate));
            TEST_EXPECT(test, ((current.calls - before) <= 7u));
            now += 1000000u;
        }
        TEST_EXPECT(test, ((result.presentation_released == 15u) && (result.graphics_completed == 16u) &&
            (current.presents == 16u) && (current.draws == 16u) && session.pending()));
        bool immediate{};
        TEST_EXPECT(test, session.progress(now, false, immediate));
        TEST_EXPECT(test, (session.next_wake(now) == 1000000u));
        const unsigned calls = current.calls;
        for (std::uint64_t ingress = 1000u; ingress < 1000000u; ingress += 1000u)
        {
            immediate = false;
            TEST_EXPECT(test, (session.progress((now + ingress), false, immediate) && !immediate && (current.calls == calls)));
            TEST_EXPECT(test, (session.next_wake(now + ingress) == (1000000u - ingress)));
        }
        now += 6000000000u;
        immediate = false;
        TEST_EXPECT(test, (session.progress(now, false, immediate) && !immediate && session.pending() &&
            (result.presentation_released == 15u)));
        const unsigned held_calls = current.calls;
        now += 1000000u;
        TEST_EXPECT(test, (session.progress(now, false, immediate, now) && (current.calls == held_calls)));
        current.held_present_fence = 0u;
        immediate = false;
        TEST_EXPECT(test, session.progress(now, false, immediate));
        TEST_EXPECT(test, ((result.presentation_released == 16u) && (session.next_wake(now) == UINT64_MAX)));
        session.close();
        for (unsigned step = 0u; session.pending() && (step < 256u); ++step)
        {
            now += 1000000u;
            TEST_EXPECT(test, session.progress(now, false, immediate));
        }
        TEST_EXPECT(test, (!session.pending() && !current.live));
    }
    for (const VkResult fault : { VK_ERROR_DEVICE_LOST, VK_ERROR_OUT_OF_HOST_MEMORY, VK_ERROR_UNKNOWN })
    {
        // Losing the final proof while paused must schedule native cleanup.
        // Neither an unrelated peer message nor a window event is guaranteed.
        SDriver current;
        current.test = &test;
        current.hold_present = true;
        driver = &current;
        CSessionNative session;
        SSessionResult result;
        TEST_EXPECT(test, session.begin(setup(false, false), result));
        std::uint64_t now = 1u;
        for (unsigned step = 0u; !current.presents && (step < 128u); ++step)
        {
            bool immediate{};
            TEST_EXPECT(test, session.progress(now, true, immediate));
            now += 1000000u;
        }
        for (unsigned step = 0u; !result.graphics_completed && (step < 32u); ++step)
        {
            bool immediate{};
            TEST_EXPECT(test, session.progress(now, false, immediate));
            now += 1000000u;
        }
        TEST_EXPECT(test, ((result.graphics_completed == 1u) && !result.presentation_released));
        current.hold_present = false;
        current.status_result = fault;
        bool immediate{};
        TEST_EXPECT(test, session.progress(now, false, immediate));
        TEST_EXPECT(test, (session.pending() && (immediate || (session.next_wake(now) != UINT64_MAX))));
        TEST_EXPECT(test, (result.first_failure.native == fault));
        if (fault == VK_ERROR_UNKNOWN)
        {
            TEST_EXPECT(test, (session.retained() && current.live && !immediate));
            const unsigned calls = current.calls;
            now += 6000000000u;
            TEST_EXPECT(test, (session.progress(now, false, immediate) && session.retained() &&
                current.live && (current.calls == calls)));
        }
        else
        {
            current.status_result = VK_SUCCESS;
            for (unsigned step = 0u; session.pending() && (step < 128u); ++step)
            {
                now += 1000000u;
                TEST_EXPECT(test, session.progress(now, false, immediate));
            }
            TEST_EXPECT(test, (!session.pending() && !current.live && (current.presents == 1u)));
            TEST_EXPECT(test, (result.outcome == ((fault == VK_ERROR_DEVICE_LOST) ?
                ESessionOutcome::device_lost : ESessionOutcome::native_failed)));
        }
    }
    for (const bool nested : { false, true })
    {
        SDriver current;
        current.test = &test;
        current.hold_graphics = current.hold_present = true;
        driver = &current;
        CSessionNative session;
        SSessionResult result;
        TEST_EXPECT(test, session.begin(setup(false, false), result));
        result.session = nested ? 9302u : 9301u;
        std::uint64_t now{};
        for (unsigned step = 0u; !current.presents && (step < 128u); ++step)
        {
            TEST_EXPECT(test, (platform::threading::query_awake_nanoseconds(now).code == platform::threading::EWaitError::none));
            bool immediate{};
            TEST_EXPECT(test, session.progress(now, true, immediate));
        }
        TEST_EXPECT(test, (current.presents == 1u));
        delay(test, 3u); // The first presentation poll has an absolute 1ms delay.
        {
            COverrunLog log{ test, nested ? "session-overrun-nested" : "session-overrun-direct" };
            current.delay_status = 1u;
            TEST_EXPECT(test, (platform::threading::query_awake_nanoseconds(now).code == platform::threading::EWaitError::none));
            const unsigned calls = current.calls;
            const std::uint64_t deadline = now + 2000000u;
            bool immediate{};
            if (nested) TEST_EXPECT(test, session.progress(now, false, immediate, deadline));
            else TEST_EXPECT(test, session.completions(now, deadline));
            TEST_EXPECT(test, ((current.calls == (calls + 1u)) && (current.delayed == 1u) && session.pending() &&
                current.live && !result.graphics_completed && !result.presentation_released));
            TEST_EXPECT(test, (session.next_wake(now) <= 1000000u));
            log.expect(test, result.session, 1u);
        }
        {
            COverrunLog log{ test, nested ? "session-overrun-nested-skipped" : "session-overrun-direct-skipped" };
            const unsigned calls = current.calls;
            // The poll is not yet due at this supplied observation. Even when
            // the wall clock is past its budget, a skipped call is not an overrun.
            if (nested)
            {
                bool immediate{};
                TEST_EXPECT(test, session.progress(now, false, immediate, (now + 1u)));
            }
            else TEST_EXPECT(test, !session.completions(now, (now + 1u)));
            TEST_EXPECT(test, !session.completions(now, now));
            TEST_EXPECT(test, (current.calls == calls));
            log.expect(test, result.session, 0u);
        }
        current.hold_graphics = current.hold_present = false;
        session.close();
        for (unsigned step = 0u; session.pending() && (step < 128u); ++step)
        {
            now += 1000000u;
            bool immediate{};
            TEST_EXPECT(test, session.progress(now, false, immediate));
        }
        TEST_EXPECT(test, (!session.pending() && !current.live));
    }
    {
        COverrunLog log{ test, "session-overrun-no-work" };
        CSessionNative inactive;
        TEST_EXPECT(test, !inactive.completions(1u, 2u));
        SDriver current;
        current.test = &test;
        driver = &current;
        CSessionNative session;
        SSessionResult result;
        TEST_EXPECT(test, session.begin(setup(false, false), result));
        result.session = 9303u;
        TEST_EXPECT(test, !session.completions(1u, 2u));
        bool immediate{};
        TEST_EXPECT(test, session.progress(1u, false, immediate, 1u));
        TEST_EXPECT(test, (immediate && !current.calls && !current.live));
        log.expect(test, result.session, 0u);
        session.close();
        for (unsigned step = 0u; session.pending() && (step < 128u); ++step)
        {
            TEST_EXPECT(test, session.progress(1u, false, immediate));
        }
        TEST_EXPECT(test, !session.pending());
    }
    driver = nullptr;
}

}   // namespace session_tests
