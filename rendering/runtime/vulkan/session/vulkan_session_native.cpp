
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_session_native.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    09 Dec 26
//
//  Resumable single-frame Vulkan ledger; every native call has a distinct step.

#include "runtime/vulkan/session/vulkan_session.hpp"
#include "platform/threading/awake_clock.hpp"

namespace rendering::vulkan
{

struct CSessionNative::SStepTiming
{
    const std::uint64_t deadline, session;
    const EStep step;
    bool active{ true };
    ~SStepTiming() noexcept
    {
        if (!active || (deadline == UINT64_MAX))
        {
            return;
        }
        std::uint64_t ended{};
        if ((platform::threading::query_awake_nanoseconds(ended).code == platform::threading::EWaitError::none) &&
            (ended > deadline))
        {
            MV_LOG(warning, "Vulkan session step exceeded supplied budget session {} step {} overrun ns {}",
                session, static_cast<unsigned>(step), (ended - deadline));
        }
    }
};

bool SSessionDispatch::resolve(const SDeviceAccess& access, const std::uint32_t index) noexcept
{
    switch (index)
    {
        case 0u:
        {
            create_swapchain = reinterpret_cast<decltype(create_swapchain)>(access.resolve(access.device, "vkCreateSwapchainKHR"));
            return create_swapchain != nullptr;
        }
        case 1u:
        {
            destroy_swapchain = reinterpret_cast<decltype(destroy_swapchain)>(access.resolve(access.device, "vkDestroySwapchainKHR"));
            return destroy_swapchain != nullptr;
        }
        case 2u:
        {
            images = reinterpret_cast<decltype(images)>(access.resolve(access.device, "vkGetSwapchainImagesKHR"));
            return images != nullptr;
        }
        case 3u:
        {
            create_pool = reinterpret_cast<decltype(create_pool)>(access.resolve(access.device, "vkCreateCommandPool"));
            return create_pool != nullptr;
        }
        case 4u:
        {
            destroy_pool = reinterpret_cast<decltype(destroy_pool)>(access.resolve(access.device, "vkDestroyCommandPool"));
            return destroy_pool != nullptr;
        }
        case 5u:
        {
            allocate_commands = reinterpret_cast<decltype(allocate_commands)>(access.resolve(access.device, "vkAllocateCommandBuffers"));
            return allocate_commands != nullptr;
        }
        case 6u:
        {
            reset_pool = reinterpret_cast<decltype(reset_pool)>(access.resolve(access.device, "vkResetCommandPool"));
            return reset_pool != nullptr;
        }
        case 7u:
        {
            create_semaphore = reinterpret_cast<decltype(create_semaphore)>(access.resolve(access.device, "vkCreateSemaphore"));
            return create_semaphore != nullptr;
        }
        case 8u:
        {
            destroy_semaphore = reinterpret_cast<decltype(destroy_semaphore)>(access.resolve(access.device, "vkDestroySemaphore"));
            return destroy_semaphore != nullptr;
        }
        case 9u:
        {
            create_fence = reinterpret_cast<decltype(create_fence)>(access.resolve(access.device, "vkCreateFence"));
            return create_fence != nullptr;
        }
        case 10u:
        {
            destroy_fence = reinterpret_cast<decltype(destroy_fence)>(access.resolve(access.device, "vkDestroyFence"));
            return destroy_fence != nullptr;
        }
        case 11u:
        {
            fence_status = reinterpret_cast<decltype(fence_status)>(access.resolve(access.device, "vkGetFenceStatus"));
            return fence_status != nullptr;
        }
        case 12u:
        {
            reset_fences = reinterpret_cast<decltype(reset_fences)>(access.resolve(access.device, "vkResetFences"));
            return reset_fences != nullptr;
        }
        case 13u:
        {
            create_view = reinterpret_cast<decltype(create_view)>(access.resolve(access.device, "vkCreateImageView"));
            return create_view != nullptr;
        }
        case 14u:
        {
            destroy_view = reinterpret_cast<decltype(destroy_view)>(access.resolve(access.device, "vkDestroyImageView"));
            return destroy_view != nullptr;
        }
        case 15u:
        {
            create_framebuffer = reinterpret_cast<decltype(create_framebuffer)>(access.resolve(access.device, "vkCreateFramebuffer"));
            return create_framebuffer != nullptr;
        }
        case 16u:
        {
            destroy_framebuffer = reinterpret_cast<decltype(destroy_framebuffer)>(access.resolve(access.device, "vkDestroyFramebuffer"));
            return destroy_framebuffer != nullptr;
        }
        case 17u:
        {
            acquire = reinterpret_cast<decltype(acquire)>(access.resolve(access.device, "vkAcquireNextImageKHR"));
            return acquire != nullptr;
        }
        case 18u:
        {
            begin = reinterpret_cast<decltype(begin)>(access.resolve(access.device, "vkBeginCommandBuffer"));
            return begin != nullptr;
        }
        case 19u:
        {
            end = reinterpret_cast<decltype(end)>(access.resolve(access.device, "vkEndCommandBuffer"));
            return end != nullptr;
        }
        case 20u:
        {
            begin_pass = reinterpret_cast<decltype(begin_pass)>(access.resolve(access.device, "vkCmdBeginRenderPass"));
            return begin_pass != nullptr;
        }
        case 21u:
        {
            end_pass = reinterpret_cast<decltype(end_pass)>(access.resolve(access.device, "vkCmdEndRenderPass"));
            return end_pass != nullptr;
        }
        case 22u:
        {
            viewport = reinterpret_cast<decltype(viewport)>(access.resolve(access.device, "vkCmdSetViewport"));
            return viewport != nullptr;
        }
        case 23u:
        {
            scissor = reinterpret_cast<decltype(scissor)>(access.resolve(access.device, "vkCmdSetScissor"));
            return scissor != nullptr;
        }
        case 24u:
        {
            bind = reinterpret_cast<decltype(bind)>(access.resolve(access.device, "vkCmdBindPipeline"));
            return bind != nullptr;
        }
        case 25u:
        {
            draw = reinterpret_cast<decltype(draw)>(access.resolve(access.device, "vkCmdDraw"));
            return draw != nullptr;
        }
        case 26u:
        {
            barrier = reinterpret_cast<decltype(barrier)>(access.resolve(access.device, "vkCmdPipelineBarrier"));
            return barrier != nullptr;
        }
        case 27u:
        {
            submit = reinterpret_cast<decltype(submit)>(access.resolve(access.device, "vkQueueSubmit"));
            return submit != nullptr;
        }
        case 28u:
        {
            present = reinterpret_cast<decltype(present)>(access.resolve(access.device, "vkQueuePresentKHR"));
            return present != nullptr;
        }
        case 29u:
        {
            if (access.enabled.maintenance == EMaintenance::khr)
            {
                release_khr = reinterpret_cast<PFN_vkReleaseSwapchainImagesKHR>(access.resolve(access.device, "vkReleaseSwapchainImagesKHR"));
                return release_khr != nullptr;
            }
            release_ext = reinterpret_cast<PFN_vkReleaseSwapchainImagesEXT>(access.resolve(access.device, "vkReleaseSwapchainImagesEXT"));
            return release_ext != nullptr;
        }
    }
    return false;
}

bool CSessionNative::begin(const SSessionSetup& setup, SSessionResult& result) noexcept
{
    if (m_active || !setup.access.device || !setup.access.resolve || (setup.access.enabled.api < VK_API_VERSION_1_1) ||
        !setup.access.enabled.swapchain_maintenance || ((setup.access.enabled.maintenance != EMaintenance::khr) &&
            (setup.access.enabled.maintenance != EMaintenance::ext)) || !setup.surface || !setup.graphics || !setup.present || !setup.pipeline || !setup.render_pass ||
        !setup.configuration.extent.width || !setup.configuration.extent.height || !setup.configuration.images ||
        (setup.configuration.images > 16u))
    {
        return false;
    }
    const bool reuse = m_resolved && setup.access.same_dispatch(m_setup.access);
    const SSessionDispatch dispatch = m_api;
    *this = {};
    if (reuse)
    {
        m_api = dispatch;
        m_resolved = true;
        m_step = EStep::swapchain;
    }
    m_setup = setup;
    m_result = &result;
    if (setup.fixture)
    {
        m_fixture = { result.acquired, result.submitted, result.accepted_presents,
            result.graphics_completed, result.presentation_released };
    }
    m_active = true; // Parent gate is raised before the first native creation.
    return true;
}

void CSessionNative::defer(const std::uint64_t now) noexcept
{
    constexpr std::uint64_t interval = 1000000u;
    m_poll_deadline = (now > (UINT64_MAX - interval)) ? UINT64_MAX : (now + interval);
}

std::uint64_t CSessionNative::next_wake(const std::uint64_t now) const noexcept
{
    if (!m_active || (m_poll_deadline == UINT64_MAX))
    {
        return UINT64_MAX;
    }
    return (m_poll_deadline > now) ? (m_poll_deadline - now) : 0u;
}

bool CSessionNative::failure(const VkResult value, const ESessionCall call, const bool cleanup) noexcept
{
    if (value == VK_SUCCESS) return false;
    SSessionFailure& failure = cleanup ? m_result->cleanup_failure : m_result->first_failure;
    if (failure.operation == ESessionCall::none) failure = { call, value };
    if (value == VK_ERROR_DEVICE_LOST)
    {
        m_lost = true;
        m_result->outcome = ESessionOutcome::device_lost;
    }
    else if (value == VK_ERROR_SURFACE_LOST_KHR)
    {
        if (!m_lost) m_result->outcome = ESessionOutcome::surface_lost;
    }
    else if ((value == VK_ERROR_OUT_OF_HOST_MEMORY) || (value == VK_ERROR_OUT_OF_DEVICE_MEMORY))
    {
        if (m_result->outcome == ESessionOutcome::success) m_result->outcome = ESessionOutcome::native_failed;
    }
    else
    {
        m_ambiguous = true;
        m_result->outcome = ESessionOutcome::retained;
    }
    m_draining = true;
    // Keep diagnostics serviceable even when the ambiguous operation cannot be
    // retried. This does not resolve any native obligation.
    if (m_ambiguous && (m_poll_deadline == UINT64_MAX)) m_poll_deadline = 0u;
    MV_LOG(error, "Vulkan session native failure session {} call {} result {} cleanup {} retained {}",
        m_result->session, static_cast<unsigned>(call), static_cast<int>(value), cleanup, m_ambiguous);
    return true;
}

bool CSessionNative::poll(const std::uint64_t now, bool& immediate) noexcept
{
    if ((m_poll_deadline != UINT64_MAX) && (now < m_poll_deadline))
    {
        return true;
    }
    if (m_graphics_pending)
    {
        const VkResult value = m_api.fence_status(m_setup.access.device, m_graphics_fence);
        if (value == VK_NOT_READY) defer(now);
        else if ((value == VK_SUCCESS) || (value == VK_ERROR_DEVICE_LOST))
        {
            if (value == VK_ERROR_DEVICE_LOST) (void)failure(value, ESessionCall::graphics_status, m_draining);
            const bool counted_submit = m_draw_submitted || m_cleanup_submitted;
            m_graphics_pending = false;
            m_draw_submitted = m_cleanup_submitted = false;
            if ((value == VK_SUCCESS) && counted_submit) ++m_result->graphics_completed;
            m_poll_deadline = UINT64_MAX;
            m_progress_time = now;
            immediate = true;
        }
        else (void)failure(value, ESessionCall::graphics_status, m_draining);
        return true;
    }
    return false;
}

bool CSessionNative::drain(const std::uint64_t now, bool& immediate) noexcept
{
    if (poll(now, immediate)) return true;
    const VkDevice device = m_setup.access.device;
    if (m_acquire_signal)
    {
        if (!m_cleanup_step)
        {
            const VkResult value = m_api.reset_fences(device, 1u, &m_graphics_fence);
            if (!failure(value, ESessionCall::reset_graphics, true)) m_cleanup_step = 1u;
            else
            {
                // There is no submitted fence to poll for this acquisition.
                // A lost-device reset supplies no semaphore-consumption proof.
                if (value == VK_ERROR_DEVICE_LOST) m_ambiguous = true;
                defer(now);
            }
            immediate = value == VK_SUCCESS;
            return true;
        }
        const VkPipelineStageFlags wait = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkSubmitInfo info{ VK_STRUCTURE_TYPE_SUBMIT_INFO };
        info.waitSemaphoreCount = 1u;
        info.pWaitSemaphores = &m_acquired_semaphore;
        info.pWaitDstStageMask = &wait;
        const VkResult value = m_api.submit(m_setup.graphics, 1u, &info, m_graphics_fence);
        if (value == VK_SUCCESS)
        {
            m_acquire_signal = false;
            m_graphics_pending = m_cleanup_submitted = true;
            if (m_setup.fixture) ++m_fixture.waits;
            ++m_result->submitted;
            m_cleanup_step = 0u;
            defer(now);
        }
        else
        {
            (void)failure(value, ESessionCall::cleanup_submit, true);
            if (value == VK_ERROR_DEVICE_LOST)
            {
                m_acquire_signal = false;
                m_graphics_pending = true;
            }
            defer(now);
        }
        return true;
    }
    if (m_cursor < m_count)
    {
        SImage& image = m_images[m_cursor];
        if (image.presentation_pending)
        {
            const VkResult value = m_api.fence_status(device, image.presented);
            if (value == VK_NOT_READY)
            {
                defer(now);
                return true;
            }
            if ((value != VK_SUCCESS) && (value != VK_ERROR_DEVICE_LOST))
            {
                (void)failure(value, ESessionCall::present_status, true);
                return true;
            }
            if (value == VK_ERROR_DEVICE_LOST) (void)failure(value, ESessionCall::present_status, true);
            else ++m_result->presentation_released;
            image.presentation_pending = false;
            m_poll_deadline = UINT64_MAX;
            m_progress_time = now;
        }
        ++m_cursor;
        m_progress_time = now;
        immediate = true;
        return true;
    }
    if (m_acquired)
    {
        VkReleaseSwapchainImagesInfoKHR info{ VK_STRUCTURE_TYPE_RELEASE_SWAPCHAIN_IMAGES_INFO_KHR };
        info.swapchain = m_swapchain;
        info.imageIndexCount = 1u;
        info.pImageIndices = &m_index;
        const VkResult value = m_api.release_khr ? m_api.release_khr(device, &info) : m_api.release_ext(device, &info);
        if ((value == VK_SUCCESS) || (value == VK_ERROR_SURFACE_LOST_KHR))
        {
            if (value != VK_SUCCESS) (void)failure(value, ESessionCall::release_image, true);
            else if (m_setup.fixture) ++m_fixture.unused;
            // Surface loss permits destruction after all device uses ended. This
            // is not counted as a successful maintenance release.
            m_acquired = false;
            m_progress_time = now;
            immediate = true;
        }
        else
        {
            (void)failure(value, ESessionCall::release_image, true);
            if (value == VK_ERROR_DEVICE_LOST) m_ambiguous = true;
            defer(now);
        }
        return true;
    }
    m_cursor = 0u;
    m_step = EStep::destroy_commands;
    if (m_setup.fixture)
    {
        const SSessionResult& result = *m_result;
        MV_LOG(info, "Vulkan session drain session {} generation {} acquired {} submitted {} accepted {} graphics {} released {}",
            result.session, result.swapchain_generation, (result.acquired - m_fixture.acquired),
            (result.submitted - m_fixture.submitted), (result.accepted_presents - m_fixture.accepted),
            (result.graphics_completed - m_fixture.completed), (result.presentation_released - m_fixture.released));
        MV_LOG(info, "Vulkan session work session {} generation {} deferred {} outdated {} draws {} waits {} enqueued {} unused {}",
            result.session, result.swapchain_generation, m_fixture.deferred, m_fixture.outdated, m_fixture.draws,
            m_fixture.waits, m_fixture.enqueued, m_fixture.unused);
        if (m_setup.changes)
        {
            MV_LOG(info, "Vulkan session changes session {} generation {} commands {} acquire suboptimal {} present suboptimal {} outdated {}",
                result.session, result.swapchain_generation, m_fixture.commands, m_fixture.suboptimal_acquire,
                m_fixture.suboptimal_present, m_fixture.outdated_present);
        }
        MV_LOG(info, "Vulkan session pending session {} generation {} image {} signal {} fences {} ambiguous {} lost {}",
            result.session, result.swapchain_generation, m_acquired, m_acquire_signal, completion_pending(), m_ambiguous, m_lost);
    }
    immediate = true;
    return true;
}

bool CSessionNative::completion_pending() const noexcept
{
    if (m_graphics_pending) return true;
    for (std::uint32_t index = 0u; index < m_count; ++index)
    {
        if (m_images[index].presentation_pending) return true;
    }
    return false;
}

void CSessionNative::diagnose(const std::uint64_t now) noexcept
{
    if (!m_progress_time) m_progress_time = now;
    constexpr std::uint64_t diagnostic_interval = 5000000000u;
    if ((now >= m_progress_time) && ((now - m_progress_time) >= diagnostic_interval) &&
        ((!m_diagnostic_time) || ((now - m_diagnostic_time) >= diagnostic_interval)))
    {
        m_diagnostic_time = now;
        std::uint32_t presentation_mask{};
        for (std::uint32_t image = 0u; image < m_count; ++image)
        {
            if (m_images[image].presentation_pending) presentation_mask |= std::uint32_t{ 1u } << image;
        }
        MV_LOG(error, "Vulkan session no progress instance {} device {} session {} resource {} swapchain generation {}",
            m_result->instance, m_result->device, m_result->session, m_result->resource, m_result->swapchain_generation);
        MV_LOG(error, "Vulkan session obligations session {} step {} graphics {} acquired {} image {} presentation mask {} retained {}",
            m_result->session,
            static_cast<unsigned>(m_step), m_graphics_pending, m_acquired, m_index, presentation_mask, m_ambiguous);
    }
}

bool CSessionNative::completions(const std::uint64_t now, const std::uint64_t deadline) noexcept
{
    if (!m_active || (now >= deadline))
    {
        return false;
    }
    SStepTiming timing{ deadline, m_result->session, m_step, false };
    timing.active = poll_completions(now);
    return timing.active;
}

bool CSessionNative::poll_completions(const std::uint64_t now) noexcept
{
    diagnose(now);
    if ((m_poll_deadline != UINT64_MAX) && (now < m_poll_deadline))
    {
        return false;
    }
    if (m_ambiguous)
    {
        defer(now);
        return false;
    }
    // One status call, rotating across graphics and all actual image fences.
    // A held graphics proof cannot starve an independent presentation proof.
    for (std::uint32_t checked = 0u; checked <= m_count; ++checked)
    {
        const std::uint32_t current = m_completion_cursor;
        m_completion_cursor = (current >= m_count) ? 0u : (current + 1u);
        if (!current)
        {
            if (!m_graphics_pending) continue;
            bool immediate{};
            (void)poll(now, immediate);
        }
        else
        {
            SImage& image = m_images[current - 1u];
            if (!image.presentation_pending) continue;
            const VkResult value = m_api.fence_status(m_setup.access.device, image.presented);
            if ((value == VK_SUCCESS) || (value == VK_ERROR_DEVICE_LOST))
            {
                image.presentation_pending = false;
                if (value == VK_SUCCESS) ++m_result->presentation_released;
                else (void)failure(value, ESessionCall::present_status, m_draining);
                m_progress_time = now;
            }
            else if (value != VK_NOT_READY) (void)failure(value, ESessionCall::present_status, m_draining);
        }
        if (completion_pending() || m_ambiguous) defer(now);
        else m_poll_deadline = UINT64_MAX;
        return true;
    }
    // An expired acquire/observation pause is not another native operation.
    m_poll_deadline = UINT64_MAX;
    return false;
}

bool CSessionNative::progress(const std::uint64_t now, const bool admission, bool& immediate,
    const std::uint64_t deadline) noexcept
{
    if (!m_active) return true;
    if (now >= deadline)
    {
        immediate = true;
        return true;
    }
    SStepTiming timing{ deadline, m_result->session, m_step };
    diagnose(now);
    if (m_ambiguous)
    {
        if ((m_poll_deadline == UINT64_MAX) || (now >= m_poll_deadline)) defer(now);
        return true;
    }
    if (!admission && m_acquired && !m_draining && (m_step < EStep::drain))
    {
        m_rebuild = m_draining = true;
    }
    if (m_draining && (m_step < EStep::drain))
    {
        m_step = EStep::drain;
        m_cursor = 0u;
    }
    if (m_step == EStep::drain) return drain(now, immediate);
    const EStep previous = m_step;
    const VkDevice device = m_setup.access.device;
    VkResult value = VK_SUCCESS;
    ESessionCall call = ESessionCall::none;
    switch (m_step)
    {
        case EStep::resolve:
        {
            m_progress_time = now;
            if (!m_api.resolve(m_setup.access, m_cursor))
            {
                m_result->outcome = ESessionOutcome::missing_entry;
                m_draining = true;
            }
            else if (++m_cursor == SSessionDispatch::k_entries)
            {
                m_cursor = 0u;
                m_resolved = true;
                m_step = EStep::swapchain;
            }
            break;
        }
        case EStep::swapchain:
        {
            VkSwapchainCreateInfoKHR info{ VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR };
            const SSurfaceConfiguration& configuration = m_setup.configuration;
            info.surface = m_setup.surface;
            info.minImageCount = configuration.images;
            info.imageFormat = configuration.format.format;
            info.imageColorSpace = configuration.format.colorSpace;
            info.imageExtent = configuration.extent;
            info.imageArrayLayers = 1u;
            info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
            const std::uint32_t families[]{ m_setup.queues.graphics, m_setup.queues.present };
            const bool distinct = families[0] != families[1];
            info.imageSharingMode = distinct ? VK_SHARING_MODE_CONCURRENT : VK_SHARING_MODE_EXCLUSIVE;
            info.queueFamilyIndexCount = distinct ? 2u : 0u;
            info.pQueueFamilyIndices = distinct ? families : nullptr;
            info.preTransform = configuration.transform;
            info.compositeAlpha = configuration.alpha;
            info.presentMode = VK_PRESENT_MODE_FIFO_KHR;
            info.clipped = VK_TRUE;
            value = m_api.create_swapchain(device, &info, nullptr, &m_swapchain);
            if ((value == VK_SUCCESS) && !m_swapchain) value = VK_ERROR_UNKNOWN;
            if (m_setup.fixture && (value == VK_SUCCESS))
            {
                const SSessionResult& result = *m_result;
                MV_LOG(info, "Vulkan session created session {} generation {} provider {} window {} surface {} revision {} width {} height {}",
                    result.session, result.swapchain_generation, result.binding.provider, result.binding.window,
                    result.binding.surface, result.binding.revision, info.imageExtent.width, info.imageExtent.height);
                MV_LOG(info, "Vulkan session configuration session {} generation {} minimum {} format {} colour {} mode {} transform {} alpha {}",
                    result.session, result.swapchain_generation, info.minImageCount, static_cast<unsigned>(info.imageFormat),
                    static_cast<unsigned>(info.imageColorSpace), static_cast<unsigned>(info.presentMode),
                    static_cast<unsigned>(info.preTransform), static_cast<unsigned>(info.compositeAlpha));
                MV_LOG(info, "Vulkan session queues session {} generation {} graphics {} present {} sharing {} families {} layers {} usage {}",
                    result.session, result.swapchain_generation, families[0], families[1], static_cast<unsigned>(info.imageSharingMode),
                    info.queueFamilyIndexCount, info.imageArrayLayers, info.imageUsage);
            }
            call = ESessionCall::swapchain;
            m_step = EStep::image_count;
            break;
        }
        case EStep::image_count:
        {
            value = m_api.images(device, m_swapchain, &m_count, nullptr);
            call = ESessionCall::images;
            if (value == VK_INCOMPLETE)
            {
                m_count = 0u;
                value = VK_SUCCESS;
                if (++m_attempts >= 3u)
                {
                    m_draining = true;
                    m_result->outcome = ESessionOutcome::limit;
                }
            }
            else if (value != VK_SUCCESS) m_count = 0u;
            else if (!m_count || (m_count > 16u))
            {
                m_count = 0u;
                m_result->outcome = ESessionOutcome::limit;
                m_draining = true;
            }
            else m_step = EStep::image_fill;
            break;
        }
        case EStep::image_fill:
        {
            const std::uint32_t capacity = m_count;
            value = m_api.images(device, m_swapchain, &m_count, m_image_handles);
            call = ESessionCall::images;
            if (m_count > capacity)
            {
                m_count = 0u;
                value = VK_ERROR_UNKNOWN;
            }
            if (value == VK_INCOMPLETE)
            {
                value = VK_SUCCESS;
                if (++m_attempts < 3u) m_step = EStep::image_count;
                else
                {
                    m_draining = true;
                    m_result->outcome = ESessionOutcome::limit;
                }
            }
            else if (value == VK_SUCCESS)
            {
                if (!m_count) value = VK_ERROR_UNKNOWN;
                for (std::uint32_t i = 0u; i < m_count; ++i)
                {
                    m_images[i].image = m_image_handles[i];
                    if (!m_images[i].image) value = VK_ERROR_UNKNOWN;
                }
                if (m_setup.fixture && (value == VK_SUCCESS))
                {
                    MV_LOG(info, "Vulkan session images session {} generation {} count {}",
                        m_result->session, m_result->swapchain_generation, m_count);
                }
                m_step = EStep::pool;
            }
            break;
        }
        case EStep::pool:
        {
            VkCommandPoolCreateInfo info{ VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
            info.queueFamilyIndex = m_setup.queues.graphics;
            value = m_api.create_pool(device, &info, nullptr, &m_pool);
            if ((value == VK_SUCCESS) && !m_pool) value = VK_ERROR_UNKNOWN;
            call = ESessionCall::pool;
            m_step = EStep::allocate;
            break;
        }
        case EStep::allocate:
        {
            VkCommandBufferAllocateInfo info{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
            info.commandPool = m_pool;
            info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            info.commandBufferCount = 1u;
            value = m_api.allocate_commands(device, &info, &m_commands);
            if ((value == VK_SUCCESS) && !m_commands) value = VK_ERROR_UNKNOWN;
            call = ESessionCall::command_buffer;
            m_step = EStep::acquire_semaphore;
            break;
        }
        case EStep::acquire_semaphore:
        case EStep::render_semaphore:
        {
            const VkSemaphoreCreateInfo info{ VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
            const bool acquire = m_step == EStep::acquire_semaphore;
            VkSemaphore& semaphore = acquire ? m_acquired_semaphore : m_images[m_cursor].finished;
            value = m_api.create_semaphore(device, &info, nullptr, &semaphore);
            if ((value == VK_SUCCESS) && !semaphore) value = VK_ERROR_UNKNOWN;
            call = acquire ? ESessionCall::acquire_semaphore : ESessionCall::render_semaphore;
            m_step = acquire ? EStep::graphics_fence : EStep::present_fence;
            break;
        }
        case EStep::graphics_fence:
        case EStep::present_fence:
        {
            const VkFenceCreateInfo info{ VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
            const bool graphics = m_step == EStep::graphics_fence;
            VkFence& fence = graphics ? m_graphics_fence : m_images[m_cursor].presented;
            value = m_api.create_fence(device, &info, nullptr, &fence);
            if ((value == VK_SUCCESS) && !fence) value = VK_ERROR_UNKNOWN;
            call = graphics ? ESessionCall::graphics_fence : ESessionCall::present_fence;
            if (graphics) m_step = EStep::view;
            else m_step = (++m_cursor < m_count) ? EStep::view : EStep::ready;
            break;
        }
        case EStep::view:
        {
            VkImageViewCreateInfo info{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
            info.image = m_images[m_cursor].image;
            info.viewType = VK_IMAGE_VIEW_TYPE_2D;
            info.format = m_setup.configuration.format.format;
            info.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u };
            value = m_api.create_view(device, &info, nullptr, &m_images[m_cursor].view);
            if ((value == VK_SUCCESS) && !m_images[m_cursor].view) value = VK_ERROR_UNKNOWN;
            call = ESessionCall::image_view;
            m_step = EStep::framebuffer;
            break;
        }
        case EStep::framebuffer:
        {
            VkFramebufferCreateInfo info{ VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO };
            info.renderPass = m_setup.render_pass;
            info.attachmentCount = 1u;
            info.pAttachments = &m_images[m_cursor].view;
            info.width = m_setup.configuration.extent.width;
            info.height = m_setup.configuration.extent.height;
            info.layers = 1u;
            value = m_api.create_framebuffer(device, &info, nullptr, &m_images[m_cursor].framebuffer);
            if ((value == VK_SUCCESS) && !m_images[m_cursor].framebuffer) value = VK_ERROR_UNKNOWN;
            call = ESessionCall::framebuffer;
            m_step = EStep::render_semaphore;
            break;
        }
        case EStep::ready:
        {
            if (!admission)
            {
                timing.active = poll_completions(now);
                immediate |= m_draining && !m_ambiguous;
                return true;
            }
            if (poll(now, immediate)) return true;
            if ((m_result->acquired == UINT64_MAX) || (m_result->submitted == UINT64_MAX) ||
                (m_result->accepted_presents == UINT64_MAX) || (m_result->graphics_completed == UINT64_MAX) ||
                (m_result->presentation_released == UINT64_MAX))
            {
                m_result->outcome = ESessionOutcome::exhausted;
                m_draining = true;
                immediate = true;
                return true;
            }
            value = m_api.acquire(device, m_swapchain, 0u, m_acquired_semaphore, VK_NULL_HANDLE, &m_index);
            call = ESessionCall::acquire;
            if ((value == VK_TIMEOUT) || (value == VK_NOT_READY))
            {
                if (m_setup.fixture) ++m_fixture.deferred;
                defer(now);
                return true;
            }
            if (value == VK_ERROR_OUT_OF_DATE_KHR)
            {
                if (m_setup.fixture) ++m_fixture.outdated;
                m_rebuild = m_outdated = m_draining = true;
                value = VK_SUCCESS;
            }
            else if ((value == VK_SUCCESS) || (value == VK_SUBOPTIMAL_KHR))
            {
                if (m_setup.changes && (value == VK_SUBOPTIMAL_KHR)) ++m_fixture.suboptimal_acquire;
                m_rebuild |= (value == VK_SUBOPTIMAL_KHR) && m_setup.rebuild_suboptimal;
                value = VK_SUCCESS;
                m_acquired = m_acquire_signal = true;
                ++m_result->acquired;
                if (m_index >= m_count) value = VK_ERROR_UNKNOWN;
                else m_step = EStep::reset_commands;
            }
            break;
        }
        case EStep::reset_commands:
        {
            SImage& image = m_images[m_index];
            if (image.presentation_pending)
            {
                if ((m_poll_deadline != UINT64_MAX) && (now < m_poll_deadline))
                {
                    return true;
                }
                value = m_api.fence_status(device, image.presented);
                if (value == VK_NOT_READY)
                {
                    defer(now);
                    return true;
                }
                if ((value == VK_SUCCESS) || (value == VK_ERROR_DEVICE_LOST))
                {
                    image.presentation_pending = false;
                    if (value == VK_SUCCESS) ++m_result->presentation_released;
                    else (void)failure(value, ESessionCall::present_status);
                    m_poll_deadline = UINT64_MAX;
                    m_progress_time = now;
                    immediate = true;
                }
                else (void)failure(value, ESessionCall::present_status);
                return true;
            }
            value = m_api.reset_pool(device, m_pool, 0u);
            call = ESessionCall::reset_commands;
            m_recorded = false;
            m_step = EStep::begin_commands;
            break;
        }
        case EStep::begin_commands:
        {
            VkCommandBufferBeginInfo info{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
            info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
            value = m_api.begin(m_commands, &info);
            call = ESessionCall::begin_commands;
            m_step = EStep::begin_pass;
            break;
        }
        case EStep::begin_pass:
        {
            const VkClearValue clear{ { { 0.0f, 0.0f, 0.0f, 1.0f } } };
            VkRenderPassBeginInfo info{ VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO };
            info.renderPass = m_setup.render_pass;
            info.framebuffer = m_images[m_index].framebuffer;
            info.renderArea.extent = m_setup.configuration.extent;
            info.clearValueCount = 1u;
            info.pClearValues = &clear;
            m_api.begin_pass(m_commands, &info, VK_SUBPASS_CONTENTS_INLINE);
            m_recorded = true;
            const VkViewport viewport{ 0.0f, 0.0f, static_cast<float>(m_setup.configuration.extent.width),
                static_cast<float>(m_setup.configuration.extent.height), 0.0f, 1.0f };
            m_api.viewport(m_commands, 0u, 1u, &viewport);
            const VkRect2D scissor{ { 0, 0 }, m_setup.configuration.extent };
            m_api.scissor(m_commands, 0u, 1u, &scissor);
            m_api.bind(m_commands, VK_PIPELINE_BIND_POINT_GRAPHICS, m_setup.pipeline);
            m_api.draw(m_commands, 3u, 1u, 0u, 0u);
            if (m_setup.changes) ++m_fixture.commands;
            m_api.end_pass(m_commands);
            VkImageMemoryBarrier barrier{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
            barrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
            barrier.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            barrier.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
            barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.image = m_images[m_index].image;
            barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u };
            m_api.barrier(m_commands, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                0u, 0u, nullptr, 0u, nullptr, 1u, &barrier);
            m_step = EStep::end_commands;
            break;
        }
        case EStep::end_commands:
        {
            value = m_api.end(m_commands);
            call = ESessionCall::end_commands;
            m_step = EStep::reset_graphics;
            break;
        }
        case EStep::reset_graphics:
        {
            value = m_api.reset_fences(device, 1u, &m_graphics_fence);
            call = ESessionCall::reset_graphics;
            m_step = EStep::submit;
            break;
        }
        case EStep::submit:
        {
            const VkPipelineStageFlags wait = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
            VkSubmitInfo info{ VK_STRUCTURE_TYPE_SUBMIT_INFO };
            info.waitSemaphoreCount = 1u;
            info.pWaitSemaphores = &m_acquired_semaphore;
            info.pWaitDstStageMask = &wait;
            info.commandBufferCount = 1u;
            info.pCommandBuffers = &m_commands;
            info.signalSemaphoreCount = 1u;
            info.pSignalSemaphores = &m_images[m_index].finished;
            value = m_api.submit(m_setup.graphics, 1u, &info, m_graphics_fence);
            call = ESessionCall::submit;
            if ((value == VK_SUCCESS) || (value == VK_ERROR_DEVICE_LOST))
            {
                m_acquire_signal = false;
                m_graphics_pending = true;
                m_draw_submitted = value == VK_SUCCESS;
                if (m_setup.fixture && m_draw_submitted) ++m_fixture.draws;
                if (value == VK_SUCCESS) ++m_result->submitted;
            }
            m_step = EStep::reset_present;
            break;
        }
        case EStep::reset_present:
        {
            value = m_api.reset_fences(device, 1u, &m_images[m_index].presented);
            call = ESessionCall::reset_present;
            m_step = EStep::present;
            break;
        }
        case EStep::present:
        {
            VkSwapchainPresentFenceInfoKHR fences{ VK_STRUCTURE_TYPE_SWAPCHAIN_PRESENT_FENCE_INFO_KHR };
            fences.swapchainCount = 1u;
            fences.pFences = &m_images[m_index].presented;
            VkPresentInfoKHR info{ VK_STRUCTURE_TYPE_PRESENT_INFO_KHR };
            info.pNext = &fences;
            info.waitSemaphoreCount = 1u;
            info.pWaitSemaphores = &m_images[m_index].finished;
            info.swapchainCount = 1u;
            info.pSwapchains = &m_swapchain;
            info.pImageIndices = &m_index;
            value = m_api.present(m_setup.present, &info);
            call = ESessionCall::present;
            if ((value == VK_SUCCESS) || (value == VK_SUBOPTIMAL_KHR) || (value == VK_ERROR_OUT_OF_DATE_KHR) ||
                (value == VK_ERROR_SURFACE_LOST_KHR) || (value == VK_ERROR_DEVICE_LOST))
            {
                m_images[m_index].presentation_pending = true;
                if (m_setup.fixture && (value != VK_ERROR_DEVICE_LOST))
                {
                    ++m_fixture.enqueued;
                    if (value == VK_SUBOPTIMAL_KHR) ++m_fixture.suboptimal_present;
                    if (value == VK_ERROR_OUT_OF_DATE_KHR) ++m_fixture.outdated_present;
                }
                m_acquired = false;
                if ((value == VK_SUCCESS) || (value == VK_SUBOPTIMAL_KHR)) ++m_result->accepted_presents;
                m_rebuild |= ((value == VK_SUBOPTIMAL_KHR) && m_setup.rebuild_suboptimal) || (value == VK_ERROR_OUT_OF_DATE_KHR);
                m_outdated |= value == VK_ERROR_OUT_OF_DATE_KHR;
                if ((value == VK_SUBOPTIMAL_KHR) || (value == VK_ERROR_OUT_OF_DATE_KHR)) value = VK_SUCCESS;
            }
            m_draining |= m_rebuild;
            m_step = EStep::ready;
            defer(now);
            break;
        }
        case EStep::destroy_commands:
        {
            if (m_pool) m_api.destroy_pool(device, m_pool, nullptr);
            m_pool = VK_NULL_HANDLE;
            m_commands = VK_NULL_HANDLE;
            m_recorded = false;
            m_step = EStep::destroy_framebuffer;
            break;
        }
        case EStep::destroy_framebuffer:
        {
            if (m_cursor == m_count)
            {
                m_step = EStep::destroy_acquire_semaphore;
                break;
            }
            SImage& image = m_images[m_cursor];
            if (image.framebuffer) m_api.destroy_framebuffer(device, image.framebuffer, nullptr);
            image.framebuffer = VK_NULL_HANDLE;
            m_step = EStep::destroy_view;
            break;
        }
        case EStep::destroy_view:
        {
            SImage& image = m_images[m_cursor];
            if (image.view) m_api.destroy_view(device, image.view, nullptr);
            image.view = VK_NULL_HANDLE;
            m_step = EStep::destroy_render_semaphore;
            break;
        }
        case EStep::destroy_render_semaphore:
        {
            SImage& image = m_images[m_cursor];
            if (image.finished) m_api.destroy_semaphore(device, image.finished, nullptr);
            image.finished = VK_NULL_HANDLE;
            m_step = EStep::destroy_present_fence;
            break;
        }
        case EStep::destroy_present_fence:
        {
            SImage& image = m_images[m_cursor];
            if (image.presented) m_api.destroy_fence(device, image.presented, nullptr);
            image.presented = VK_NULL_HANDLE;
            ++m_cursor;
            m_step = EStep::destroy_framebuffer;
            break;
        }
        case EStep::destroy_acquire_semaphore:
        {
            if (m_acquired_semaphore) m_api.destroy_semaphore(device, m_acquired_semaphore, nullptr);
            m_acquired_semaphore = VK_NULL_HANDLE;
            m_step = EStep::destroy_graphics_fence;
            break;
        }
        case EStep::destroy_graphics_fence:
        {
            if (m_graphics_fence) m_api.destroy_fence(device, m_graphics_fence, nullptr);
            m_graphics_fence = VK_NULL_HANDLE;
            m_step = EStep::destroy_swapchain;
            break;
        }
        case EStep::destroy_swapchain:
        {
            if (m_swapchain)
            {
                m_api.destroy_swapchain(device, m_swapchain, nullptr);
                if (m_setup.fixture)
                {
                    bool children = m_pool || m_commands || m_acquired_semaphore || m_graphics_fence;
                    for (const SImage& image : m_images)
                    {
                        children |= image.framebuffer || image.view || image.finished || image.presented;
                    }
                    MV_LOG(info, "Vulkan session destroyed session {} generation {} children {}",
                        m_result->session, m_result->swapchain_generation, children);
                }
            }
            m_swapchain = VK_NULL_HANDLE;
            m_step = EStep::done;
            break;
        }
        case EStep::done:
        {
            m_active = false;
            m_poll_deadline = UINT64_MAX;
            break;
        }
        case EStep::drain:
        {
            break;
        }
    }
    if (value != VK_SUCCESS) (void)failure(value, call);
    if (m_step != previous) m_progress_time = now;
    immediate = !m_ambiguous;
    return true;
}

}   // namespace rendering::vulkan
