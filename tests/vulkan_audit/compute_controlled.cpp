
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    compute_controlled.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    10 Dec 26
//
//  Controlled dedicated compute memory and one-shot execution outcomes.

#include "rendering/runtime/vulkan/compute/vulkan_compute_buffer.hpp"
#include "rendering/runtime/vulkan/compute/vulkan_compute_native.hpp"
#include "tests/vulkan_audit/session_controlled.hpp"
#include "tests/support/test_context.hpp"
#include "platform/threading/awake_clock.hpp"
#include <cstring>
#include <chrono>
#include <thread>
#include <type_traits>

namespace compute_tests
{

using namespace rendering::vulkan;

template<typename T> static T handle(const std::uintptr_t value) noexcept
{
    if constexpr (std::is_pointer_v<T>)
    {
        return reinterpret_cast<T>(value);
    }
    else
    {
        return static_cast<T>(value);
    }
}

template<typename T> static std::uintptr_t identity(const T value) noexcept
{
    if constexpr (std::is_pointer_v<T>)
    {
        return reinterpret_cast<std::uintptr_t>(value);
    }
    else
    {
        return static_cast<std::uintptr_t>(value);
    }
}

//==============================================================================
//  Buffer allocation, mapping and readback
//==============================================================================

struct SMemoryDriver
{
    tests::TTestContext* test{};
    EComputePrepCall failure{};
    bool coherent{}, dedicated{}, partial{}, missing{}, buffer{}, allocation{}, mapped{};
    std::uint32_t values[256]{};
    std::uint32_t memory_bits{ 1u }, expected_type{};
    std::uint32_t flushes{}, invalidates{}, destroys{}, frees{}, maps{}, unmaps{};
};

static SMemoryDriver* memory_driver{};

static VKAPI_ATTR VkResult VKAPI_CALL create_buffer(const VkDevice, const VkBufferCreateInfo* const info,
    const VkAllocationCallbacks* const, VkBuffer* const output)
{
    SMemoryDriver& state = *memory_driver;
    TEST_EXPECT(*state.test, (info->size == 1024u) && (info->usage == VK_BUFFER_USAGE_STORAGE_BUFFER_BIT) &&
        (info->sharingMode == VK_SHARING_MODE_EXCLUSIVE));
    if ((state.failure == EComputePrepCall::buffer_create) && !state.partial)
    {
        return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    }
    *output = handle<VkBuffer>(31u);
    state.buffer = true;
    return (state.failure == EComputePrepCall::buffer_create) ? VK_ERROR_OUT_OF_DEVICE_MEMORY : VK_SUCCESS;
}

static VKAPI_ATTR void VKAPI_CALL destroy_buffer(const VkDevice, const VkBuffer value,
    const VkAllocationCallbacks* const)
{
    SMemoryDriver& state = *memory_driver;
    TEST_EXPECT(*state.test, (identity(value) == 31u) && state.buffer && !state.mapped);
    state.buffer = false;
    ++state.destroys;
}

static VKAPI_ATTR void VKAPI_CALL requirements(const VkDevice, const VkBufferMemoryRequirementsInfo2* const info,
    VkMemoryRequirements2* const output)
{
    SMemoryDriver& state = *memory_driver;
    TEST_EXPECT(*state.test, (info->buffer == handle<VkBuffer>(31u)) &&
        (output->sType == VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2));
    output->memoryRequirements.size = 1024u;
    output->memoryRequirements.alignment = 16u;
    output->memoryRequirements.memoryTypeBits = state.memory_bits;
    VkMemoryDedicatedRequirements* const dedicated = static_cast<VkMemoryDedicatedRequirements*>(output->pNext);
    TEST_EXPECT(*state.test, dedicated && (dedicated->sType == VK_STRUCTURE_TYPE_MEMORY_DEDICATED_REQUIREMENTS));
    if (dedicated) dedicated->requiresDedicatedAllocation = state.dedicated;
    if (state.failure == EComputePrepCall::requirements) output->memoryRequirements.size = 512u;
}

static VKAPI_ATTR VkResult VKAPI_CALL allocate(const VkDevice, const VkMemoryAllocateInfo* const info,
    const VkAllocationCallbacks* const, VkDeviceMemory* const output)
{
    SMemoryDriver& state = *memory_driver;
    TEST_EXPECT(*state.test, (info->allocationSize == 1024u) &&
        (info->memoryTypeIndex == state.expected_type));
    TEST_EXPECT(*state.test, (info->pNext != nullptr) == state.dedicated);
    if (info->pNext)
    {
        const VkMemoryDedicatedAllocateInfo* const dedicated = static_cast<const VkMemoryDedicatedAllocateInfo*>(info->pNext);
        TEST_EXPECT(*state.test, (dedicated->sType == VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO) &&
            (dedicated->buffer == handle<VkBuffer>(31u)));
    }
    if ((state.failure == EComputePrepCall::memory_allocate) && !state.partial)
    {
        return VK_ERROR_OUT_OF_HOST_MEMORY;
    }
    *output = handle<VkDeviceMemory>(32u);
    state.allocation = true;
    return (state.failure == EComputePrepCall::memory_allocate) ? VK_ERROR_OUT_OF_HOST_MEMORY : VK_SUCCESS;
}

static VKAPI_ATTR void VKAPI_CALL free_memory(const VkDevice, const VkDeviceMemory value,
    const VkAllocationCallbacks* const)
{
    SMemoryDriver& state = *memory_driver;
    TEST_EXPECT(*state.test, (identity(value) == 32u) && state.allocation && !state.mapped && !state.buffer);
    state.allocation = false;
    ++state.frees;
}

static VKAPI_ATTR VkResult VKAPI_CALL bind_buffer(const VkDevice, const VkBuffer buffer,
    const VkDeviceMemory allocation, const VkDeviceSize offset)
{
    SMemoryDriver& state = *memory_driver;
    TEST_EXPECT(*state.test, (identity(buffer) == 31u) && (identity(allocation) == 32u) && !offset);
    return (state.failure == EComputePrepCall::memory_bind) ? VK_ERROR_OUT_OF_DEVICE_MEMORY : VK_SUCCESS;
}

static VKAPI_ATTR VkResult VKAPI_CALL map_memory(const VkDevice, const VkDeviceMemory allocation,
    const VkDeviceSize offset, const VkDeviceSize size, const VkMemoryMapFlags flags, void** const output)
{
    SMemoryDriver& state = *memory_driver;
    TEST_EXPECT(*state.test, (identity(allocation) == 32u) && !offset && (size == 1024u) && !flags);
    ++state.maps;
    if ((state.failure == EComputePrepCall::memory_map) && !state.partial)
    {
        return VK_ERROR_MEMORY_MAP_FAILED;
    }
    *output = state.values;
    state.mapped = true;
    return (state.failure == EComputePrepCall::memory_map) ? VK_ERROR_MEMORY_MAP_FAILED : VK_SUCCESS;
}

static VKAPI_ATTR void VKAPI_CALL unmap_memory(const VkDevice, const VkDeviceMemory allocation)
{
    SMemoryDriver& state = *memory_driver;
    TEST_EXPECT(*state.test, (identity(allocation) == 32u) && state.mapped);
    state.mapped = false;
    ++state.unmaps;
}

static VKAPI_ATTR VkResult VKAPI_CALL flush_memory(const VkDevice, const std::uint32_t count,
    const VkMappedMemoryRange* const ranges)
{
    SMemoryDriver& state = *memory_driver;
    TEST_EXPECT(*state.test, (count == 1u) && (identity(ranges->memory) == 32u) &&
        !ranges->offset && (ranges->size == VK_WHOLE_SIZE) && state.mapped);
    ++state.flushes;
    return (state.failure == EComputePrepCall::flush) ? VK_ERROR_OUT_OF_HOST_MEMORY : VK_SUCCESS;
}

static VKAPI_ATTR VkResult VKAPI_CALL invalidate_memory(const VkDevice, const std::uint32_t count,
    const VkMappedMemoryRange* const ranges)
{
    SMemoryDriver& state = *memory_driver;
    TEST_EXPECT(*state.test, (count == 1u) && (identity(ranges->memory) == 32u) &&
        !ranges->offset && (ranges->size == VK_WHOLE_SIZE) && state.mapped);
    ++state.invalidates;
    return (state.failure == EComputePrepCall::invalidate) ? VK_ERROR_OUT_OF_HOST_MEMORY : VK_SUCCESS;
}

static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL resolve_memory(const VkDevice, const char* const name)
{
    if (memory_driver->missing && (std::strcmp(name, "vkInvalidateMappedMemoryRanges") == 0))
    {
        return nullptr;
    }
    if (std::strcmp(name, "vkCreateBuffer") == 0)
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&create_buffer);
    }
    if (std::strcmp(name, "vkDestroyBuffer") == 0)
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&destroy_buffer);
    }
    if (std::strcmp(name, "vkGetBufferMemoryRequirements2") == 0)
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&requirements);
    }
    if (std::strcmp(name, "vkAllocateMemory") == 0)
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&allocate);
    }
    if (std::strcmp(name, "vkFreeMemory") == 0)
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&free_memory);
    }
    if (std::strcmp(name, "vkBindBufferMemory") == 0)
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&bind_buffer);
    }
    if (std::strcmp(name, "vkMapMemory") == 0)
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&map_memory);
    }
    if (std::strcmp(name, "vkUnmapMemory") == 0)
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&unmap_memory);
    }
    if (std::strcmp(name, "vkFlushMappedMemoryRanges") == 0)
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&flush_memory);
    }
    if (std::strcmp(name, "vkInvalidateMappedMemoryRanges") == 0)
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&invalidate_memory);
    }
    return nullptr;
}

static SDeviceAccess access(const PFN_vkGetDeviceProcAddr resolve) noexcept
{
    SDeviceAccess value;
    value.instance = 1u;
    value.generation = 1u;
    value.enabled.api = VK_API_VERSION_1_1;
    value.enabled.queues.compute = 2u;
    value.device = handle<VkDevice>(11u);
    value.resolve = resolve;
    return value;
}

static void memory_case(tests::TTestContext& test, const EComputePrepCall fault,
    const bool coherent, const bool partial = false, const bool no_type = false,
    const bool dedicated = false, const bool missing = false,
    const std::uint32_t mismatch = UINT32_MAX, const std::uint32_t second_mismatch = UINT32_MAX,
    const std::uint32_t selection = 0u, const bool untouched = false) noexcept
{
    SMemoryDriver state;
    state.test = &test;
    state.failure = fault;
    state.coherent = coherent;
    state.partial = partial;
    state.dedicated = dedicated;
    state.missing = missing;
    state.memory_bits = (selection == 2u) ? 2u : ((selection == 1u) ? 3u : 1u);
    state.expected_type = selection ? 1u : 0u;
    memory_driver = &state;
    VkPhysicalDeviceMemoryProperties properties{};
    properties.memoryTypeCount = selection ? 2u : 1u;
    properties.memoryTypes[0].propertyFlags = no_type ? VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT :
        (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | (coherent ? VK_MEMORY_PROPERTY_HOST_COHERENT_BIT : 0u));
    properties.memoryTypes[0].heapIndex = 0u;
    if (selection)
    {
        properties.memoryTypes[0].propertyFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
        properties.memoryTypes[1].propertyFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
            VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        properties.memoryTypes[1].heapIndex = 0u;
    }
    properties.memoryHeapCount = 1u;
    properties.memoryHeaps[0].size = 4096u;
    SComputeReport report;
    report.operation = 1u;
    report.outcome = EComputeOutcome::success;
    CComputeBuffer buffer;
    TEST_EXPECT(test, buffer.begin(access(&resolve_memory), properties, 64u, report));
    for (std::uint32_t step = 0u; !buffer.ready() && !buffer.finished() && !buffer.retained() && (step < 48u); ++step)
    {
        bool continuation{};
        TEST_EXPECT(test, buffer.advance(UINT64_MAX, continuation));
        TEST_EXPECT(test, continuation || buffer.ready() || buffer.finished() || buffer.retained());
    }
    if (buffer.ready())
    {
        TEST_EXPECT(test, (fault == EComputePrepCall::none) || (fault == EComputePrepCall::invalidate));
        for (std::uint32_t i = 0u; i < 256u; ++i)
        {
            TEST_EXPECT(test, state.values[i] == UINT32_MAX);
            if (!untouched) state.values[i] = (3u * i) + 7u;
        }
        if (!untouched && (mismatch < 256u)) state.values[mismatch] ^= 1u;
        if (!untouched && (second_mismatch < 256u)) state.values[second_mismatch] ^= 1u;
        buffer.request_readback();
        for (std::uint32_t step = 0u; !buffer.finished() && !buffer.retained() && (step < 8u); ++step)
        {
            bool continuation{};
            TEST_EXPECT(test, buffer.advance(UINT64_MAX, continuation));
        }
        TEST_EXPECT(test, buffer.finished());
        TEST_EXPECT(test, !state.buffer && !state.allocation && !state.mapped);
        TEST_EXPECT(test, (state.flushes == (coherent ? 0u : 1u)) &&
            (state.invalidates == (coherent ? 0u : 1u)));
        if (fault == EComputePrepCall::invalidate)
        {
            TEST_EXPECT(test, !report.values_valid && !report.checked &&
                (report.first_call == EComputePrepCall::invalidate));
        }
        else
        {
            if (untouched)
            {
                TEST_EXPECT(test, report.values_valid && (report.checked == 256u) &&
                    (report.values[0] == UINT32_MAX) && (report.values[255] == UINT32_MAX) &&
                    (report.mismatches == 256u) && (report.first_mismatch == 0u) &&
                    (report.first_expected == 7u) && (report.first_actual == UINT32_MAX) &&
                    !report.verification_passed && (report.outcome == EComputeOutcome::verification_failed));
            }
            else
            {
                TEST_EXPECT(test, report.values_valid && (report.checked == 256u) &&
                    (report.values[255] == (772u ^ ((mismatch == 255u) ? 1u : 0u))) &&
                    (report.first_mismatch == mismatch));
                TEST_EXPECT(test, report.mismatches == static_cast<std::uint32_t>(mismatch < 256u) +
                    static_cast<std::uint32_t>(second_mismatch < 256u));
            }
            if (selection) TEST_EXPECT(test, (report.memory_type == 1u) && report.memory_coherent);
        }
    }
    else if (partial && ((fault == EComputePrepCall::buffer_create) ||
        (fault == EComputePrepCall::memory_allocate) || (fault == EComputePrepCall::memory_map)))
    {
        TEST_EXPECT(test, buffer.retained() && (report.outcome == EComputeOutcome::retained));
    }
    else
    {
        TEST_EXPECT(test, buffer.finished() && !state.buffer && !state.allocation && !state.mapped);
        TEST_EXPECT(test, !report.values_valid && !report.checked && !report.readback_attempted);
        TEST_EXPECT(test, report.outcome != EComputeOutcome::success);
    }
    memory_driver = nullptr;
}

//==============================================================================
//  Command submission and completion
//==============================================================================

struct SExecutionDriver
{
    tests::TTestContext* test{};
    EComputeCall fault{};
    VkResult submit_result{ VK_SUCCESS }, status_result{ VK_SUCCESS };
    bool partial{}, missing{}, peer{}, hold{}, delay_resolve{}, descriptors{}, commands{}, fence{};
    std::uint32_t family{ 2u };
    std::uint32_t creates{}, destroys{}, writes{}, barriers{}, dispatches{}, submits{}, statuses{}, resolves{};
};

static SExecutionDriver* execution_driver{};
static std::uint32_t peer_mismatch_word{ UINT32_MAX };
static SExecutionDriver retained_execution;

static VKAPI_ATTR VkResult VKAPI_CALL create_descriptors(const VkDevice, const VkDescriptorPoolCreateInfo* const info,
    const VkAllocationCallbacks* const, VkDescriptorPool* const output)
{
    SExecutionDriver& state = *execution_driver;
    TEST_EXPECT(*state.test, (info->maxSets == 1u) && (info->poolSizeCount == 1u) &&
        (info->pPoolSizes->type == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER) && (info->pPoolSizes->descriptorCount == 1u));
    if ((state.fault == EComputeCall::descriptor_pool) && !state.partial)
    {
        return VK_ERROR_OUT_OF_HOST_MEMORY;
    }
    state.descriptors = true;
    ++state.creates;
    *output = handle<VkDescriptorPool>(51u);
    return (state.fault == EComputeCall::descriptor_pool) ? VK_ERROR_OUT_OF_HOST_MEMORY : VK_SUCCESS;
}

static VKAPI_ATTR void VKAPI_CALL destroy_descriptors(const VkDevice, const VkDescriptorPool pool,
    const VkAllocationCallbacks* const)
{
    SExecutionDriver& state = *execution_driver;
    TEST_EXPECT(*state.test, (identity(pool) == 51u) && state.descriptors && !state.commands);
    state.descriptors = false;
    ++state.destroys;
}

static VKAPI_ATTR VkResult VKAPI_CALL allocate_descriptor(const VkDevice,
    const VkDescriptorSetAllocateInfo* const info, VkDescriptorSet* const output)
{
    SExecutionDriver& state = *execution_driver;
    TEST_EXPECT(*state.test, (identity(info->descriptorPool) == 51u) && (info->descriptorSetCount == 1u) &&
        (identity(info->pSetLayouts[0]) == (state.peer ? 105u : 45u)));
    if ((state.fault == EComputeCall::descriptor_allocate) && !state.partial)
    {
        return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    }
    *output = handle<VkDescriptorSet>(52u);
    return (state.fault == EComputeCall::descriptor_allocate) ? VK_ERROR_OUT_OF_DEVICE_MEMORY : VK_SUCCESS;
}

static VKAPI_ATTR void VKAPI_CALL write_descriptor(const VkDevice, const std::uint32_t count,
    const VkWriteDescriptorSet* const writes, const std::uint32_t copies,
    const VkCopyDescriptorSet* const)
{
    SExecutionDriver& state = *execution_driver;
    TEST_EXPECT(*state.test, (count == 1u) && !copies && (identity(writes->dstSet) == 52u) &&
        (writes->descriptorCount == 1u) && (writes->descriptorType == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER) &&
        (identity(writes->pBufferInfo->buffer) == 31u) && !writes->pBufferInfo->offset &&
        (writes->pBufferInfo->range == 1024u));
    ++state.writes;
}

static VKAPI_ATTR VkResult VKAPI_CALL create_commands(const VkDevice, const VkCommandPoolCreateInfo* const info,
    const VkAllocationCallbacks* const, VkCommandPool* const output)
{
    SExecutionDriver& state = *execution_driver;
    TEST_EXPECT(*state.test, info->queueFamilyIndex == state.family);
    if ((state.fault == EComputeCall::command_pool) && !state.partial)
    {
        return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    }
    state.commands = true;
    ++state.creates;
    *output = handle<VkCommandPool>(53u);
    return (state.fault == EComputeCall::command_pool) ? VK_ERROR_OUT_OF_DEVICE_MEMORY : VK_SUCCESS;
}

static VKAPI_ATTR void VKAPI_CALL destroy_commands(const VkDevice, const VkCommandPool pool,
    const VkAllocationCallbacks* const)
{
    SExecutionDriver& state = *execution_driver;
    TEST_EXPECT(*state.test, (identity(pool) == 53u) && state.commands);
    state.commands = false;
    ++state.destroys;
}

static VKAPI_ATTR VkResult VKAPI_CALL allocate_commands(const VkDevice,
    const VkCommandBufferAllocateInfo* const info, VkCommandBuffer* const output)
{
    SExecutionDriver& state = *execution_driver;
    TEST_EXPECT(*state.test, (identity(info->commandPool) == 53u) &&
        (info->level == VK_COMMAND_BUFFER_LEVEL_PRIMARY) && (info->commandBufferCount == 1u));
    if ((state.fault == EComputeCall::command_allocate) && !state.partial)
    {
        return VK_ERROR_OUT_OF_HOST_MEMORY;
    }
    *output = handle<VkCommandBuffer>(54u);
    return (state.fault == EComputeCall::command_allocate) ? VK_ERROR_OUT_OF_HOST_MEMORY : VK_SUCCESS;
}

static VKAPI_ATTR VkResult VKAPI_CALL create_fence(const VkDevice, const VkFenceCreateInfo* const info,
    const VkAllocationCallbacks* const, VkFence* const output)
{
    SExecutionDriver& state = *execution_driver;
    TEST_EXPECT(*state.test, !info->flags);
    if ((state.fault == EComputeCall::fence_create) && !state.partial)
    {
        return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    }
    state.fence = true;
    ++state.creates;
    *output = handle<VkFence>(55u);
    return (state.fault == EComputeCall::fence_create) ? VK_ERROR_OUT_OF_DEVICE_MEMORY : VK_SUCCESS;
}

static VKAPI_ATTR void VKAPI_CALL destroy_fence(const VkDevice, const VkFence fence,
    const VkAllocationCallbacks* const)
{
    SExecutionDriver& state = *execution_driver;
    TEST_EXPECT(*state.test, (identity(fence) == 55u) && state.fence && !state.commands && !state.descriptors);
    state.fence = false;
    ++state.destroys;
}

static VKAPI_ATTR VkResult VKAPI_CALL begin_commands(const VkCommandBuffer command,
    const VkCommandBufferBeginInfo* const info)
{
    SExecutionDriver& state = *execution_driver;
    TEST_EXPECT(*state.test, (identity(command) == 54u) &&
        (info->flags == VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT));
    return (state.fault == EComputeCall::command_begin) ? VK_ERROR_OUT_OF_HOST_MEMORY : VK_SUCCESS;
}

static VKAPI_ATTR VkResult VKAPI_CALL end_commands(const VkCommandBuffer command)
{
    TEST_EXPECT(*execution_driver->test, identity(command) == 54u);
    return (execution_driver->fault == EComputeCall::command_end) ? VK_ERROR_OUT_OF_HOST_MEMORY : VK_SUCCESS;
}

static VKAPI_ATTR void VKAPI_CALL command_barrier(const VkCommandBuffer command,
    const VkPipelineStageFlags source, const VkPipelineStageFlags destination,
    const VkDependencyFlags, const std::uint32_t memory_count, const VkMemoryBarrier* const,
    const std::uint32_t buffer_count, const VkBufferMemoryBarrier* const barrier,
    const std::uint32_t image_count, const VkImageMemoryBarrier* const)
{
    SExecutionDriver& state = *execution_driver;
    const bool read = (state.barriers & 1u) != 0u;
    TEST_EXPECT(*state.test, (identity(command) == 54u) && !memory_count && (buffer_count == 1u) &&
        !image_count && (barrier->srcQueueFamilyIndex == VK_QUEUE_FAMILY_IGNORED) &&
        (barrier->dstQueueFamilyIndex == VK_QUEUE_FAMILY_IGNORED) && (identity(barrier->buffer) == 31u) &&
        !barrier->offset && (barrier->size == 1024u));
    TEST_EXPECT(*state.test, (source == (read ? VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT : VK_PIPELINE_STAGE_HOST_BIT)) &&
        (destination == (read ? VK_PIPELINE_STAGE_HOST_BIT : VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT)) &&
        (barrier->srcAccessMask == (read ? VK_ACCESS_SHADER_WRITE_BIT : VK_ACCESS_HOST_WRITE_BIT)) &&
        (barrier->dstAccessMask == (read ? VK_ACCESS_HOST_READ_BIT : VK_ACCESS_SHADER_WRITE_BIT)));
    ++state.barriers;
}

static VKAPI_ATTR void VKAPI_CALL bind_pipeline(const VkCommandBuffer command,
    const VkPipelineBindPoint point, const VkPipeline pipeline)
{
    TEST_EXPECT(*execution_driver->test, (identity(command) == 54u) &&
        (point == VK_PIPELINE_BIND_POINT_COMPUTE) &&
        (identity(pipeline) == (execution_driver->peer ? 103u : 43u)));
}

static VKAPI_ATTR void VKAPI_CALL bind_descriptor(const VkCommandBuffer command,
    const VkPipelineBindPoint point, const VkPipelineLayout layout, const std::uint32_t first,
    const std::uint32_t count, const VkDescriptorSet* const sets,
    const std::uint32_t offsets, const std::uint32_t* const)
{
    TEST_EXPECT(*execution_driver->test, (identity(command) == 54u) &&
        (point == VK_PIPELINE_BIND_POINT_COMPUTE) &&
        (identity(layout) == (execution_driver->peer ? 104u : 44u)) &&
        !first && (count == 1u) && (identity(sets[0]) == 52u) && !offsets);
}

static VKAPI_ATTR void VKAPI_CALL dispatch(const VkCommandBuffer command,
    const std::uint32_t x, const std::uint32_t y, const std::uint32_t z)
{
    SExecutionDriver& state = *execution_driver;
    TEST_EXPECT(*state.test, (identity(command) == 54u) && (x == 4u) && (y == 1u) && (z == 1u));
    ++state.dispatches;
}

static VKAPI_ATTR VkResult VKAPI_CALL submit(const VkQueue queue, const std::uint32_t count,
    const VkSubmitInfo* const info, const VkFence fence)
{
    SExecutionDriver& state = *execution_driver;
    TEST_EXPECT(*state.test, (identity(queue) == (state.peer ? (state.family + 1u) : 41u)) && (count == 1u) &&
        (info->commandBufferCount == 1u) && (identity(info->pCommandBuffers[0]) == 54u) &&
        (identity(fence) == 55u));
    ++state.submits;
    return state.submit_result;
}

static VKAPI_ATTR VkResult VKAPI_CALL fence_status(const VkDevice, const VkFence fence)
{
    SExecutionDriver& state = *execution_driver;
    TEST_EXPECT(*state.test, identity(fence) == 55u);
    ++state.statuses;
    if (state.hold) return VK_NOT_READY;
    if (state.peer && memory_driver && memory_driver->mapped)
    {
        for (std::uint32_t i = 0u; i < 256u; ++i) memory_driver->values[i] = (3u * i) + 7u;
        if (peer_mismatch_word < 256u) memory_driver->values[peer_mismatch_word] ^= 1u;
    }
    if ((state.fault == EComputeCall::fence_status) && (state.statuses == 1u))
    {
        return state.status_result;
    }
    return ((state.fault == EComputeCall::fence_status) &&
        (state.status_result == VK_ERROR_VALIDATION_FAILED_EXT)) ? state.status_result : VK_SUCCESS;
}

static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL resolve_execution(const VkDevice, const char* const name)
{
    ++execution_driver->resolves;
    if (execution_driver->delay_resolve && (execution_driver->resolves == 1u))
        std::this_thread::sleep_for(std::chrono::milliseconds{ 2 });
    if (execution_driver->missing && (std::strcmp(name, "vkGetFenceStatus") == 0))
    {
        return nullptr;
    }
    struct SEntry { const char* name; PFN_vkVoidFunction entry; };
    const SEntry entries[]{
        { "vkCreateDescriptorPool", reinterpret_cast<PFN_vkVoidFunction>(&create_descriptors) },
        { "vkDestroyDescriptorPool", reinterpret_cast<PFN_vkVoidFunction>(&destroy_descriptors) },
        { "vkAllocateDescriptorSets", reinterpret_cast<PFN_vkVoidFunction>(&allocate_descriptor) },
        { "vkUpdateDescriptorSets", reinterpret_cast<PFN_vkVoidFunction>(&write_descriptor) },
        { "vkCreateCommandPool", reinterpret_cast<PFN_vkVoidFunction>(&create_commands) },
        { "vkDestroyCommandPool", reinterpret_cast<PFN_vkVoidFunction>(&destroy_commands) },
        { "vkAllocateCommandBuffers", reinterpret_cast<PFN_vkVoidFunction>(&allocate_commands) },
        { "vkCreateFence", reinterpret_cast<PFN_vkVoidFunction>(&create_fence) },
        { "vkDestroyFence", reinterpret_cast<PFN_vkVoidFunction>(&destroy_fence) },
        { "vkBeginCommandBuffer", reinterpret_cast<PFN_vkVoidFunction>(&begin_commands) },
        { "vkEndCommandBuffer", reinterpret_cast<PFN_vkVoidFunction>(&end_commands) },
        { "vkCmdPipelineBarrier", reinterpret_cast<PFN_vkVoidFunction>(&command_barrier) },
        { "vkCmdBindPipeline", reinterpret_cast<PFN_vkVoidFunction>(&bind_pipeline) },
        { "vkCmdBindDescriptorSets", reinterpret_cast<PFN_vkVoidFunction>(&bind_descriptor) },
        { "vkCmdDispatch", reinterpret_cast<PFN_vkVoidFunction>(&dispatch) },
        { "vkQueueSubmit", reinterpret_cast<PFN_vkVoidFunction>(&submit) },
        { "vkGetFenceStatus", reinterpret_cast<PFN_vkVoidFunction>(&fence_status) }
    };
    for (const SEntry& entry : entries)
    {
        if (std::strcmp(name, entry.name) == 0)
        {
            return entry.entry;
        }
    }
    return nullptr;
}

static void execution_case(tests::TTestContext& test, const EComputeCall fault,
    const VkResult submit_result = VK_SUCCESS, const VkResult status_result = VK_SUCCESS,
    const bool partial = false, const bool missing = false, const bool cancel = false) noexcept
{
    SExecutionDriver state;
    state.test = &test;
    state.fault = fault;
    state.submit_result = submit_result;
    state.status_result = status_result;
    state.partial = partial;
    state.missing = missing;
    execution_driver = &state;
    SComputeSetup setup;
    setup.access = access(&resolve_execution);
    setup.queue = handle<VkQueue>(41u);
    setup.family = 2u;
    setup.pipeline = handle<VkPipeline>(43u);
    setup.layout = handle<VkPipelineLayout>(44u);
    setup.descriptor_set_layout = handle<VkDescriptorSetLayout>(45u);
    setup.buffer = handle<VkBuffer>(31u);
    SComputeExecutionResult report;
    report.instance = report.device = report.operation = report.resource = report.buffer_grant = 1u;
    CComputeNative native;
    TEST_EXPECT(test, native.begin(setup, report));
    if (cancel) native.cancel();
    std::uint64_t now{};
    TEST_EXPECT(test, platform::threading::query_awake_nanoseconds(now).code ==
        platform::threading::EWaitError::none);
    for (std::uint32_t step = 0u; native.pending() && !native.retained() && (step < 48u); ++step)
    {
        bool continuation{};
        TEST_EXPECT(test, native.advance(now, UINT64_MAX, continuation));
        now += 1000000u;
    }
    TEST_EXPECT(test, state.submits <= 1u);
    if ((submit_result == VK_ERROR_VALIDATION_FAILED_EXT) ||
        ((fault == EComputeCall::fence_status) && (status_result == VK_ERROR_VALIDATION_FAILED_EXT)) ||
        (partial && ((fault == EComputeCall::descriptor_pool) ||
            (fault == EComputeCall::descriptor_allocate) || (fault == EComputeCall::command_pool) ||
            (fault == EComputeCall::command_allocate) || (fault == EComputeCall::fence_create))))
    {
        TEST_EXPECT(test, native.pending() && native.retained() && !report.execution_cleanup_complete);
    }
    else
    {
        TEST_EXPECT(test, !native.pending() && !native.retained() && report.execution_cleanup_complete);
        TEST_EXPECT(test, !state.descriptors && !state.commands && !state.fence &&
            (state.creates == state.destroys));
    }
    if ((fault == EComputeCall::none) && !cancel && !missing && (submit_result == VK_SUCCESS))
    {
        TEST_EXPECT(test, (state.writes == 1u) && (state.barriers == 2u) &&
            (state.dispatches == 1u) && (state.submits == 1u) &&
            (report.submissions == 1u) && (report.completions == 1u) &&
            (report.outcome == EComputeOutcome::success));
    }
    if (cancel)
    {
        TEST_EXPECT(test, !state.dispatches && !state.submits &&
            (report.outcome == EComputeOutcome::cancelled));
    }
    if (fault == EComputeCall::submit)
    {
        TEST_EXPECT(test, (state.submits == 1u) && !report.submissions && !report.completions &&
            (report.first_call == EComputeCall::submit));
        if (submit_result == VK_ERROR_DEVICE_LOST)
        {
            TEST_EXPECT(test, (report.outcome == EComputeOutcome::device_lost) &&
                native.admission_failed() && (state.statuses == 1u));
        }
    }
    if (fault == EComputeCall::fence_status)
    {
        TEST_EXPECT(test, (state.submits == 1u) && (report.submissions == 1u) &&
            (report.first_call == ((status_result == VK_NOT_READY) ? EComputeCall::none : EComputeCall::fence_status)));
        if (status_result == VK_ERROR_OUT_OF_DEVICE_MEMORY)
        {
            TEST_EXPECT(test, native.admission_failed() && (state.statuses == 2u) &&
                (report.outcome == EComputeOutcome::native_failed) && (report.completions == 1u));
        }
        if (status_result == VK_ERROR_DEVICE_LOST)
        {
            TEST_EXPECT(test, native.admission_failed() && !report.completions &&
                (report.outcome == EComputeOutcome::device_lost));
        }
    }
    execution_driver = nullptr;
}

static void timing_case(tests::TTestContext& test) noexcept
{
    session_tests::COverrunLog log{ test, "compute-native-overrun" };
    SExecutionDriver state;
    state.test = &test;
    state.hold = true;
    execution_driver = &state;
    SComputeSetup setup;
    setup.access = access(&resolve_execution);
    setup.queue = handle<VkQueue>(41u);
    setup.family = 2u;
    setup.pipeline = handle<VkPipeline>(43u);
    setup.layout = handle<VkPipelineLayout>(44u);
    setup.descriptor_set_layout = handle<VkDescriptorSetLayout>(45u);
    setup.buffer = handle<VkBuffer>(31u);
    SComputeExecutionResult report;
    report.instance = report.device = report.operation = report.resource =
        report.buffer_grant = 1u;
    CComputeNative native;
    TEST_EXPECT(test, native.begin(setup, report));
    std::uint64_t now{};
    TEST_EXPECT(test, platform::threading::query_awake_nanoseconds(now).code ==
        platform::threading::EWaitError::none);
    bool continuation{};
    TEST_EXPECT(test, native.advance(now, now, continuation));
    TEST_EXPECT(test, continuation && !state.resolves && !state.creates && !state.submits);
    state.delay_resolve = true;
    continuation = false;
    TEST_EXPECT(test, native.advance(now, now + 500000u, continuation));
    TEST_EXPECT(test, (state.resolves == 1u) && continuation && !state.creates && !state.submits);
    state.delay_resolve = false;
    for (std::uint32_t step = 0u; (state.submits < 1u) && (step < 48u); ++step)
    {
        const std::uint32_t before = state.resolves + state.creates + state.writes +
            state.barriers + state.dispatches + state.submits + state.statuses + state.destroys;
        continuation = false;
        TEST_EXPECT(test, native.advance(now, UINT64_MAX, continuation));
        const std::uint32_t after = state.resolves + state.creates + state.writes +
            state.barriers + state.dispatches + state.submits + state.statuses + state.destroys;
        // The two barriers and dispatch form one recording step. Submission stays separate.
        TEST_EXPECT(test, (after >= before) && (((after - before) <= 1u) ||
            (((after - before) == 3u) && (state.barriers == 2u) && !state.submits)));
    }
    TEST_EXPECT(test, (state.submits == 1u) && (report.submissions == 1u) &&
        !report.completions && native.pending());
    std::this_thread::sleep_for(std::chrono::seconds{ 6 });
    TEST_EXPECT(test, platform::threading::query_awake_nanoseconds(now).code ==
        platform::threading::EWaitError::none);
    TEST_EXPECT(test, native.next_wake(now) == 0u);
    continuation = false;
    TEST_EXPECT(test, native.advance(now, UINT64_MAX, continuation));
    TEST_EXPECT(test, (state.statuses == 1u) && native.pending() && !report.completions &&
        (native.next_wake(now) == 1000000u));
    continuation = false;
    TEST_EXPECT(test, native.advance(now + 500000u, UINT64_MAX, continuation));
    TEST_EXPECT(test, (state.statuses == 1u) && (native.next_wake(now + 500000u) == 500000u));
    state.hold = false;
    for (std::uint32_t step = 0u; native.pending() && (step < 8u); ++step)
    {
        continuation = false;
        TEST_EXPECT(test, native.advance(now + 1000000u, UINT64_MAX, continuation));
    }
    TEST_EXPECT(test, !native.pending() && !native.retained() && (state.submits == 1u) &&
        (state.statuses == 2u) && (report.completions == 1u) &&
        report.execution_cleanup_complete && !state.descriptors && !state.commands && !state.fence);
    log.expect(test, report.operation, 1u, "Vulkan compute native call overran deadline operation ");
    execution_driver = nullptr;
}

//==============================================================================
//  Pipeline and compute peer integration
//==============================================================================

struct SPeerDriver
{
    tests::TTestContext* test{};
    PFN_vkGetDeviceProcAddr fallback{};
    bool graphics_calls{};
    bool set[2]{}, layout[2]{}, pipeline[2]{};
};

static SPeerDriver peer_driver;
static SMemoryDriver peer_memory;
static SExecutionDriver peer_execution;

static VKAPI_ATTR VkResult VKAPI_CALL peer_set(const VkDevice, const VkDescriptorSetLayoutCreateInfo* const info,
    const VkAllocationCallbacks* const, VkDescriptorSetLayout* const output)
{
    TEST_EXPECT(*peer_driver.test, (info->bindingCount == 1u) && !info->flags &&
        !info->pBindings->binding && (info->pBindings->descriptorType == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER) &&
        (info->pBindings->descriptorCount == 1u) && (info->pBindings->stageFlags == VK_SHADER_STAGE_COMPUTE_BIT));
    const std::uint32_t index = peer_driver.set[0] ? 1u : 0u;
    TEST_EXPECT(*peer_driver.test, !peer_driver.set[index]);
    peer_driver.set[index] = true;
    *output = handle<VkDescriptorSetLayout>(105u + (100u * index));
    return VK_SUCCESS;
}

static VKAPI_ATTR void VKAPI_CALL peer_destroy_set(const VkDevice, const VkDescriptorSetLayout value,
    const VkAllocationCallbacks* const)
{
    const std::uint64_t raw = identity(value);
    const std::uint32_t index = (raw == 105u) ? 0u : ((raw == 205u) ? 1u : 2u);
    TEST_EXPECT(*peer_driver.test, (index < 2u) && peer_driver.set[index] && !peer_driver.layout[index]);
    if (index < 2u) peer_driver.set[index] = false;
}

static VKAPI_ATTR VkResult VKAPI_CALL peer_layout(const VkDevice device, const VkPipelineLayoutCreateInfo* const info,
    const VkAllocationCallbacks* const allocator, VkPipelineLayout* const output)
{
    if (!info->setLayoutCount)
    {
        const PFN_vkCreatePipelineLayout fallback = reinterpret_cast<PFN_vkCreatePipelineLayout>(
            peer_driver.fallback(device, "vkCreatePipelineLayout"));
        return fallback(device, info, allocator, output);
    }
    const std::uint64_t raw = identity(info->pSetLayouts[0]);
    const std::uint32_t index = (raw == 105u) ? 0u : ((raw == 205u) ? 1u : 2u);
    TEST_EXPECT(*peer_driver.test, (info->setLayoutCount == 1u) && (index < 2u) &&
        peer_driver.set[index] && !peer_driver.layout[index] && !info->pushConstantRangeCount);
    if (index >= 2u) return VK_ERROR_VALIDATION_FAILED_EXT;
    peer_driver.layout[index] = true;
    *output = handle<VkPipelineLayout>(104u + (100u * index));
    return VK_SUCCESS;
}

static VKAPI_ATTR void VKAPI_CALL peer_destroy_layout(const VkDevice device, const VkPipelineLayout value,
    const VkAllocationCallbacks* const allocator)
{
    const std::uint64_t raw = identity(value);
    if ((raw != 104u) && (raw != 204u))
    {
        const PFN_vkDestroyPipelineLayout fallback = reinterpret_cast<PFN_vkDestroyPipelineLayout>(
            peer_driver.fallback(device, "vkDestroyPipelineLayout"));
        fallback(device, value, allocator);
        return;
    }
    const std::uint32_t index = (raw == 104u) ? 0u : 1u;
    TEST_EXPECT(*peer_driver.test, peer_driver.layout[index] && !peer_driver.pipeline[index]);
    peer_driver.layout[index] = false;
}

static VKAPI_ATTR VkResult VKAPI_CALL peer_pipeline(const VkDevice, const VkPipelineCache cache,
    const std::uint32_t count, const VkComputePipelineCreateInfo* const info,
    const VkAllocationCallbacks* const, VkPipeline* const output)
{
    const std::uint64_t raw = identity(info->layout);
    const std::uint32_t index = (raw == 104u) ? 0u : ((raw == 204u) ? 1u : 2u);
    TEST_EXPECT(*peer_driver.test, !cache && (count == 1u) && (index < 2u) &&
        (info->stage.stage == VK_SHADER_STAGE_COMPUTE_BIT) &&
        (std::strcmp(info->stage.pName, "compute_u32") == 0) &&
        peer_driver.layout[index] && !peer_driver.pipeline[index] && (info->basePipelineIndex == -1));
    if (index >= 2u) return VK_ERROR_VALIDATION_FAILED_EXT;
    peer_driver.pipeline[index] = true;
    *output = handle<VkPipeline>(103u + (100u * index));
    return VK_SUCCESS;
}

static VKAPI_ATTR void VKAPI_CALL peer_destroy_pipeline(const VkDevice device, const VkPipeline value,
    const VkAllocationCallbacks* const allocator)
{
    const std::uint64_t raw = identity(value);
    if ((raw != 103u) && (raw != 203u))
    {
        const PFN_vkDestroyPipeline fallback = reinterpret_cast<PFN_vkDestroyPipeline>(
            peer_driver.fallback(device, "vkDestroyPipeline"));
        fallback(device, value, allocator);
        return;
    }
    const std::uint32_t index = (raw == 103u) ? 0u : 1u;
    TEST_EXPECT(*peer_driver.test, peer_driver.pipeline[index]);
    peer_driver.pipeline[index] = false;
}

static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL resolve_peer(const VkDevice device, const char* const name)
{
    if (std::strcmp(name, "vkCreateDescriptorSetLayout") == 0)
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&peer_set);
    }
    if (std::strcmp(name, "vkDestroyDescriptorSetLayout") == 0)
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&peer_destroy_set);
    }
    if (std::strcmp(name, "vkCreatePipelineLayout") == 0)
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&peer_layout);
    }
    if (std::strcmp(name, "vkDestroyPipelineLayout") == 0)
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&peer_destroy_layout);
    }
    if (std::strcmp(name, "vkCreateComputePipelines") == 0)
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&peer_pipeline);
    }
    if (std::strcmp(name, "vkDestroyPipeline") == 0)
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&peer_destroy_pipeline);
    }
    const PFN_vkVoidFunction memory = resolve_memory(device, name);
    if (memory) return memory;
    if (!peer_driver.graphics_calls)
    {
        const PFN_vkVoidFunction execution = resolve_execution(device, name);
        if (execution) return execution;
    }
    return peer_driver.fallback ? peer_driver.fallback(device, name) : nullptr;
}

PFN_vkGetDeviceProcAddr peer_native(tests::TTestContext& test,
    const PFN_vkGetDeviceProcAddr fallback, const bool graphics_calls) noexcept
{
    peer_driver = {};
    peer_driver.test = &test;
    peer_driver.fallback = fallback;
    peer_driver.graphics_calls = graphics_calls;
    peer_memory = {};
    peer_memory.test = &test;
    peer_memory.coherent = true;
    memory_driver = &peer_memory;
    peer_execution = {};
    peer_execution.test = &test;
    peer_execution.peer = true;
    peer_execution.family = 0u;
    execution_driver = &peer_execution;
    peer_mismatch_word = UINT32_MAX;
    return &resolve_peer;
}

std::uint32_t peer_submits() noexcept { return peer_execution.submits; }
std::uint32_t peer_dispatches() noexcept { return peer_execution.dispatches; }
void peer_hold(const bool hold) noexcept { peer_execution.hold = hold; }
void peer_partial_map() noexcept
{
    peer_memory.failure = EComputePrepCall::memory_map;
    peer_memory.partial = true;
}
void peer_noncoherent() noexcept { peer_memory.coherent = false; }
void peer_mismatch(const std::uint32_t word) noexcept { peer_mismatch_word = word; }
void peer_graphics_calls(const bool graphics_calls) noexcept { peer_driver.graphics_calls = graphics_calls; }
void peer_unknown_status() noexcept
{
    peer_execution.fault = EComputeCall::fence_status;
    peer_execution.status_result = VK_ERROR_VALIDATION_FAILED_EXT;
}
SComputeSetup retained_setup(tests::TTestContext& test, const SDeviceAccess& access) noexcept
{
    retained_execution = {};
    retained_execution.test = &test;
    retained_execution.fault = EComputeCall::fence_status;
    retained_execution.status_result = VK_ERROR_VALIDATION_FAILED_EXT;
    execution_driver = &retained_execution;
    SComputeSetup setup;
    setup.access = access;
    setup.access.resolve = &resolve_execution;
    setup.queue = handle<VkQueue>(41u);
    setup.family = 2u;
    setup.pipeline = handle<VkPipeline>(43u);
    setup.layout = handle<VkPipelineLayout>(44u);
    setup.descriptor_set_layout = handle<VkDescriptorSetLayout>(45u);
    setup.buffer = handle<VkBuffer>(31u);
    return setup;
}
bool retained_live() noexcept
{
    return retained_execution.descriptors && retained_execution.commands && retained_execution.fence &&
        (retained_execution.submits == 1u) && (retained_execution.statuses == 1u);
}
std::uint32_t peer_live() noexcept
{
    return static_cast<std::uint32_t>(peer_driver.set[0]) + static_cast<std::uint32_t>(peer_driver.set[1]) +
        static_cast<std::uint32_t>(peer_driver.layout[0]) + static_cast<std::uint32_t>(peer_driver.layout[1]) +
        static_cast<std::uint32_t>(peer_driver.pipeline[0]) + static_cast<std::uint32_t>(peer_driver.pipeline[1]) +
        static_cast<std::uint32_t>(peer_memory.buffer) +
        static_cast<std::uint32_t>(peer_memory.allocation) + static_cast<std::uint32_t>(peer_execution.descriptors) +
        static_cast<std::uint32_t>(peer_execution.commands) + static_cast<std::uint32_t>(peer_execution.fence);
}

void controlled_cases(tests::TTestContext& test)
{
    timing_case(test);
    memory_case(test, EComputePrepCall::none, true);
    memory_case(test, EComputePrepCall::none, false, false, false, true);
    for (const std::uint32_t index : { 0u, 127u, 255u })
    {
        memory_case(test, EComputePrepCall::none, true, false, false, false, false, index);
    }
    memory_case(test, EComputePrepCall::none, true, false, false, false, false, 0u, 127u);
    memory_case(test, EComputePrepCall::none, true, false, false, false, false,
        UINT32_MAX, UINT32_MAX, 1u);
    memory_case(test, EComputePrepCall::none, true, false, false, false, false,
        UINT32_MAX, UINT32_MAX, 2u);
    memory_case(test, EComputePrepCall::none, true, false, false, false, false,
        UINT32_MAX, UINT32_MAX, 0u, true);
    for (const EComputePrepCall fault : { EComputePrepCall::buffer_create, EComputePrepCall::requirements,
        EComputePrepCall::memory_allocate, EComputePrepCall::memory_bind, EComputePrepCall::memory_map,
        EComputePrepCall::flush, EComputePrepCall::invalidate })
    {
        memory_case(test, fault, (fault != EComputePrepCall::flush) &&
            (fault != EComputePrepCall::invalidate));
    }
    memory_case(test, EComputePrepCall::none, true, false, true);
    memory_case(test, EComputePrepCall::none, true, false, false, false, true);
    memory_case(test, EComputePrepCall::buffer_create, true, true);
    memory_case(test, EComputePrepCall::memory_allocate, true, true);
    memory_case(test, EComputePrepCall::memory_map, true, true);
    execution_case(test, EComputeCall::none);
    execution_case(test, EComputeCall::none, VK_SUCCESS, VK_SUCCESS, false, false, true);
    for (const EComputeCall fault : { EComputeCall::descriptor_pool, EComputeCall::descriptor_allocate,
        EComputeCall::command_pool, EComputeCall::command_allocate, EComputeCall::fence_create,
        EComputeCall::command_begin, EComputeCall::command_end })
    {
        execution_case(test, fault);
    }
    execution_case(test, EComputeCall::none, VK_SUCCESS, VK_SUCCESS, false, true);
    execution_case(test, EComputeCall::submit, VK_ERROR_OUT_OF_HOST_MEMORY);
    execution_case(test, EComputeCall::submit, VK_ERROR_OUT_OF_DEVICE_MEMORY);
    execution_case(test, EComputeCall::submit, VK_ERROR_DEVICE_LOST, VK_ERROR_DEVICE_LOST);
    execution_case(test, EComputeCall::submit, VK_ERROR_VALIDATION_FAILED_EXT);
    execution_case(test, EComputeCall::fence_status, VK_SUCCESS, VK_NOT_READY);
    execution_case(test, EComputeCall::fence_status, VK_SUCCESS, VK_ERROR_OUT_OF_DEVICE_MEMORY);
    execution_case(test, EComputeCall::fence_status, VK_SUCCESS, VK_ERROR_DEVICE_LOST);
    execution_case(test, EComputeCall::fence_status, VK_SUCCESS, VK_ERROR_VALIDATION_FAILED_EXT);
    execution_case(test, EComputeCall::descriptor_pool, VK_SUCCESS, VK_SUCCESS, true);
    execution_case(test, EComputeCall::descriptor_allocate, VK_SUCCESS, VK_SUCCESS, true);
    execution_case(test, EComputeCall::command_pool, VK_SUCCESS, VK_SUCCESS, true);
    execution_case(test, EComputeCall::command_allocate, VK_SUCCESS, VK_SUCCESS, true);
    execution_case(test, EComputeCall::fence_create, VK_SUCCESS, VK_SUCCESS, true);
}

}   // namespace compute_tests
