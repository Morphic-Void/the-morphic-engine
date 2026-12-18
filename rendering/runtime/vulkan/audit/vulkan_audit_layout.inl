#pragma once
#include <cstdint>
#include "types/fp16data_t.hpp"
#include "schema/reference_types.hpp"

namespace rendering_audit_v1
{

using b8 = std::int8_t;

enum class RenderingAuditProfile : std::uint32_t
{
    vulkan_device_audit_v1 = 1u,
};

enum class RenderingAuditClock : std::uint32_t
{
    system_awake_ns = 1u,
};

enum class VulkanAuditQueryStatus : std::uint32_t
{
    success = 1u,
    unsupported = 2u,
    unavailable = 3u,
    not_requested = 4u,
    failed = 5u,
    limited = 6u,
};

enum class VulkanAuditQueryKind : std::uint32_t
{
    bootstrap = 1u,
    devices = 2u,
    properties = 3u,
    features = 4u,
    identity = 5u,
    driver = 6u,
    maintenance = 7u,
    queues = 8u,
    memory = 9u,
    extensions = 10u,
    formats = 11u,
    shaders = 12u,
    surface = 13u,
    image = 14u,
    budget = 15u,
};

enum class VulkanAuditQueryPath : std::uint32_t
{
    none = 0u,
    legacy = 1u,
    core11 = 2u,
    core12 = 3u,
    core13 = 4u,
    khr = 5u,
    ext = 6u,
    observation = 7u,
};

struct VulkanAuditExtent3D
{
    std::uint32_t width;
    std::uint32_t height;
    std::uint32_t depth;
};

struct VulkanAuditPhysicalDeviceLimits
{
    std::uint32_t maxImageDimension1D;
    std::uint32_t maxImageDimension2D;
    std::uint32_t maxImageDimension3D;
    std::uint32_t maxImageDimensionCube;
    std::uint32_t maxImageArrayLayers;
    std::uint32_t maxTexelBufferElements;
    std::uint32_t maxUniformBufferRange;
    std::uint32_t maxStorageBufferRange;
    std::uint32_t maxPushConstantsSize;
    std::uint32_t maxMemoryAllocationCount;
    std::uint32_t maxSamplerAllocationCount;
    std::uint64_t bufferImageGranularity;
    std::uint64_t sparseAddressSpaceSize;
    std::uint32_t maxBoundDescriptorSets;
    std::uint32_t maxPerStageDescriptorSamplers;
    std::uint32_t maxPerStageDescriptorUniformBuffers;
    std::uint32_t maxPerStageDescriptorStorageBuffers;
    std::uint32_t maxPerStageDescriptorSampledImages;
    std::uint32_t maxPerStageDescriptorStorageImages;
    std::uint32_t maxPerStageDescriptorInputAttachments;
    std::uint32_t maxPerStageResources;
    std::uint32_t maxDescriptorSetSamplers;
    std::uint32_t maxDescriptorSetUniformBuffers;
    std::uint32_t maxDescriptorSetUniformBuffersDynamic;
    std::uint32_t maxDescriptorSetStorageBuffers;
    std::uint32_t maxDescriptorSetStorageBuffersDynamic;
    std::uint32_t maxDescriptorSetSampledImages;
    std::uint32_t maxDescriptorSetStorageImages;
    std::uint32_t maxDescriptorSetInputAttachments;
    std::uint32_t maxVertexInputAttributes;
    std::uint32_t maxVertexInputBindings;
    std::uint32_t maxVertexInputAttributeOffset;
    std::uint32_t maxVertexInputBindingStride;
    std::uint32_t maxVertexOutputComponents;
    std::uint32_t maxTessellationGenerationLevel;
    std::uint32_t maxTessellationPatchSize;
    std::uint32_t maxTessellationControlPerVertexInputComponents;
    std::uint32_t maxTessellationControlPerVertexOutputComponents;
    std::uint32_t maxTessellationControlPerPatchOutputComponents;
    std::uint32_t maxTessellationControlTotalOutputComponents;
    std::uint32_t maxTessellationEvaluationInputComponents;
    std::uint32_t maxTessellationEvaluationOutputComponents;
    std::uint32_t maxGeometryShaderInvocations;
    std::uint32_t maxGeometryInputComponents;
    std::uint32_t maxGeometryOutputComponents;
    std::uint32_t maxGeometryOutputVertices;
    std::uint32_t maxGeometryTotalOutputComponents;
    std::uint32_t maxFragmentInputComponents;
    std::uint32_t maxFragmentOutputAttachments;
    std::uint32_t maxFragmentDualSrcAttachments;
    std::uint32_t maxFragmentCombinedOutputResources;
    std::uint32_t maxComputeSharedMemorySize;
    std::uint32_t maxComputeWorkGroupCount[3];
    std::uint32_t maxComputeWorkGroupInvocations;
    std::uint32_t maxComputeWorkGroupSize[3];
    std::uint32_t subPixelPrecisionBits;
    std::uint32_t subTexelPrecisionBits;
    std::uint32_t mipmapPrecisionBits;
    std::uint32_t maxDrawIndexedIndexValue;
    std::uint32_t maxDrawIndirectCount;
    float maxSamplerLodBias;
    float maxSamplerAnisotropy;
    std::uint32_t maxViewports;
    std::uint32_t maxViewportDimensions[2];
    float viewportBoundsRange[2];
    std::uint32_t viewportSubPixelBits;
    std::uint64_t minMemoryMapAlignment;
    std::uint64_t minTexelBufferOffsetAlignment;
    std::uint64_t minUniformBufferOffsetAlignment;
    std::uint64_t minStorageBufferOffsetAlignment;
    std::int32_t minTexelOffset;
    std::uint32_t maxTexelOffset;
    std::int32_t minTexelGatherOffset;
    std::uint32_t maxTexelGatherOffset;
    float minInterpolationOffset;
    float maxInterpolationOffset;
    std::uint32_t subPixelInterpolationOffsetBits;
    std::uint32_t maxFramebufferWidth;
    std::uint32_t maxFramebufferHeight;
    std::uint32_t maxFramebufferLayers;
    std::uint32_t framebufferColorSampleCounts;
    std::uint32_t framebufferDepthSampleCounts;
    std::uint32_t framebufferStencilSampleCounts;
    std::uint32_t framebufferNoAttachmentsSampleCounts;
    std::uint32_t maxColorAttachments;
    std::uint32_t sampledImageColorSampleCounts;
    std::uint32_t sampledImageIntegerSampleCounts;
    std::uint32_t sampledImageDepthSampleCounts;
    std::uint32_t sampledImageStencilSampleCounts;
    std::uint32_t storageImageSampleCounts;
    std::uint32_t maxSampleMaskWords;
    b8 timestampComputeAndGraphics;
    float timestampPeriod;
    std::uint32_t maxClipDistances;
    std::uint32_t maxCullDistances;
    std::uint32_t maxCombinedClipAndCullDistances;
    std::uint32_t discreteQueuePriorities;
    float pointSizeRange[2];
    float lineWidthRange[2];
    float pointSizeGranularity;
    float lineWidthGranularity;
    b8 strictLines;
    b8 standardSampleLocations;
    std::uint64_t optimalBufferCopyOffsetAlignment;
    std::uint64_t optimalBufferCopyRowPitchAlignment;
    std::uint64_t nonCoherentAtomSize;
};

struct VulkanAuditPhysicalDeviceSparseProperties
{
    b8 residencyStandard2DBlockShape;
    b8 residencyStandard2DMultisampleBlockShape;
    b8 residencyStandard3DBlockShape;
    b8 residencyAlignedMipSize;
    b8 residencyNonResidentStrict;
};

struct VulkanAuditPhysicalDeviceProperties
{
    std::uint32_t apiVersion;
    std::uint32_t driverVersion;
    std::uint32_t vendorID;
    std::uint32_t deviceID;
    std::uint32_t deviceType;
    ::schema::STextReference deviceName;
    std::uint8_t pipelineCacheUUID[16];
    VulkanAuditPhysicalDeviceLimits limits;
    VulkanAuditPhysicalDeviceSparseProperties sparseProperties;
};

struct VulkanAuditPhysicalDeviceFeatures
{
    b8 robustBufferAccess;
    b8 fullDrawIndexUint32;
    b8 imageCubeArray;
    b8 independentBlend;
    b8 geometryShader;
    b8 tessellationShader;
    b8 sampleRateShading;
    b8 dualSrcBlend;
    b8 logicOp;
    b8 multiDrawIndirect;
    b8 drawIndirectFirstInstance;
    b8 depthClamp;
    b8 depthBiasClamp;
    b8 fillModeNonSolid;
    b8 depthBounds;
    b8 wideLines;
    b8 largePoints;
    b8 alphaToOne;
    b8 multiViewport;
    b8 samplerAnisotropy;
    b8 textureCompressionETC2;
    b8 textureCompressionASTC_LDR;
    b8 textureCompressionBC;
    b8 occlusionQueryPrecise;
    b8 pipelineStatisticsQuery;
    b8 vertexPipelineStoresAndAtomics;
    b8 fragmentStoresAndAtomics;
    b8 shaderTessellationAndGeometryPointSize;
    b8 shaderImageGatherExtended;
    b8 shaderStorageImageExtendedFormats;
    b8 shaderStorageImageMultisample;
    b8 shaderStorageImageReadWithoutFormat;
    b8 shaderStorageImageWriteWithoutFormat;
    b8 shaderUniformBufferArrayDynamicIndexing;
    b8 shaderSampledImageArrayDynamicIndexing;
    b8 shaderStorageBufferArrayDynamicIndexing;
    b8 shaderStorageImageArrayDynamicIndexing;
    b8 shaderClipDistance;
    b8 shaderCullDistance;
    b8 shaderFloat64;
    b8 shaderInt64;
    b8 shaderInt16;
    b8 shaderResourceResidency;
    b8 shaderResourceMinLod;
    b8 sparseBinding;
    b8 sparseResidencyBuffer;
    b8 sparseResidencyImage2D;
    b8 sparseResidencyImage3D;
    b8 sparseResidency2Samples;
    b8 sparseResidency4Samples;
    b8 sparseResidency8Samples;
    b8 sparseResidency16Samples;
    b8 sparseResidencyAliased;
    b8 variableMultisampleRate;
    b8 inheritedQueries;
};

struct VulkanAuditQueueFamilyProperties
{
    std::uint32_t queueFlags;
    std::uint32_t queueCount;
    std::uint32_t timestampValidBits;
    VulkanAuditExtent3D minImageTransferGranularity;
};

struct VulkanAuditMemoryHeap
{
    std::uint64_t size;
    std::uint32_t flags;
};

struct VulkanAuditMemoryType
{
    std::uint32_t propertyFlags;
    std::uint32_t heapIndex;
};

struct VulkanAuditConformanceVersion
{
    std::uint8_t major;
    std::uint8_t minor;
    std::uint8_t subminor;
    std::uint8_t patch;
};

struct VulkanAuditPhysicalDeviceIDProperties
{
    std::uint8_t deviceUUID[16];
    std::uint8_t driverUUID[16];
    std::uint8_t deviceLUID[8];
    std::uint32_t deviceNodeMask;
    b8 deviceLUIDValid;
};

struct VulkanAuditPhysicalDeviceDrmPropertiesEXT
{
    b8 hasPrimary;
    b8 hasRender;
    std::int64_t primaryMajor;
    std::int64_t primaryMinor;
    std::int64_t renderMajor;
    std::int64_t renderMinor;
};

struct VulkanAuditPhysicalDevicePCIBusInfoPropertiesEXT
{
    std::uint32_t pciDomain;
    std::uint32_t pciBus;
    std::uint32_t pciDevice;
    std::uint32_t pciFunction;
};

struct VulkanAuditPhysicalDeviceDriverProperties
{
    std::uint32_t driverID;
    ::schema::STextReference driverName;
    ::schema::STextReference driverInfo;
    VulkanAuditConformanceVersion conformanceVersion;
};

struct VulkanAuditFormatProperties
{
    std::uint32_t linearTilingFeatures;
    std::uint32_t optimalTilingFeatures;
    std::uint32_t bufferFeatures;
};

struct VulkanAuditBounds
{
    std::uint32_t attempts;
    std::uint32_t devices;
    std::uint32_t queues;
    std::uint32_t layers;
    std::uint32_t extensions;
    std::uint32_t aggregate_extensions;
    std::uint32_t calls;
};

struct VulkanAuditDiagnostic
{
    std::uint32_t severity;
    std::uint32_t type;
    std::int32_t id;
    ::schema::STextReference name;
    ::schema::STextReference text;
};

struct VulkanAuditLayer
{
    ::schema::STextReference name;
    ::schema::STextReference description;
    std::uint32_t spec_version;
    std::uint32_t implementation_version;
    b8 enabled;
};

struct VulkanAuditExtension
{
    std::uint32_t device;
    std::uint32_t source;
    ::schema::STextReference name;
    std::uint32_t spec_version;
    b8 enabled_instance;
};

struct VulkanAuditFormat
{
    std::uint32_t format;
    VulkanAuditFormatProperties properties;
};

struct VulkanAuditQuery
{
    std::uint32_t subject;
    VulkanAuditQueryKind kind;
    VulkanAuditQueryStatus status;
    VulkanAuditQueryPath path;
    b8 has_vk_result;
    std::int32_t vk_result;
    std::uint32_t limit;
    std::uint64_t requested;
    std::uint64_t allowed;
    ::schema::STextReference diagnostic;
};

struct VulkanAuditAssociation
{
    std::uint32_t device;
    std::uint32_t platform_adapter;
    std::uint32_t match;
    std::uint8_t luid[8];
    std::uint32_t node_mask;
};

struct VulkanAuditDevice
{
    std::uint32_t id;
    std::uint32_t effective_api;
    b8 baseline;
    ::schema::SSpanReference properties;
    ::schema::SSpanReference features;
    b8 identity_queried;
    VulkanAuditPhysicalDeviceIDProperties identity;
    b8 drm_queried;
    VulkanAuditPhysicalDeviceDrmPropertiesEXT drm;
    b8 pci_queried;
    VulkanAuditPhysicalDevicePCIBusInfoPropertiesEXT pci;
    b8 driver_queried;
    VulkanAuditPhysicalDeviceDriverProperties driver;
    b8 maintenance_queried;
    b8 maintenance;
    b8 khr_maintenance;
    b8 ext_maintenance;
    b8 swapchain;
    b8 khr_dependencies;
    b8 ext_dependencies;
    b8 google_hlsl;
    b8 google_user_type;
    b8 non_semantic;
    b8 spirv14;
    b8 float_controls;
    ::schema::SSpanReference queues;
    ::schema::SSpanReference memory_heaps;
    ::schema::SSpanReference memory_types;
    ::schema::SSpanReference extensions;
    ::schema::SSpanReference formats;
};

struct RenderingAuditHeader
{
    std::uint32_t version;
    RenderingAuditProfile profile;
    std::uint64_t owner;
    std::uint64_t capture;
    std::uint64_t begin_ns;
    std::uint64_t end_ns;
    RenderingAuditClock clock;
    b8 inventory_complete;
    VulkanAuditQueryStatus platform_status;
    std::uint64_t platform_provider;
    std::uint64_t platform_capture;
    std::uint64_t platform_revision;
    std::uint32_t platform_service_status;
    std::uint32_t platform_last_update;
    std::uint32_t platform_failure_stage;
    std::uint32_t platform_failure_reason;
    std::uint32_t platform_error_domain;
    std::uint32_t platform_native_error;
    b8 platform_in_progress;
    std::uint64_t platform_completed_capture;
    std::uint32_t loader_api;
    std::uint32_t instance_api;
    std::uint32_t application_ceiling;
    std::uint32_t instance_profile;
    std::uint32_t validation_mode;
    b8 enabled_khr;
    b8 enabled_ext;
    std::uint32_t native_calls;
    VulkanAuditBounds bounds;
    ::schema::STextReference library_name;
    ::schema::STextReference library_path;
    std::uint32_t bootstrap_calls;
    std::uint32_t layer_attempts;
    std::uint32_t global_attempts;
    std::uint32_t validation_attempts;
    std::uint64_t diagnostic_total;
    std::uint64_t diagnostic_errors;
    std::uint64_t diagnostic_truncated;
    std::uint64_t diagnostic_dropped;
    std::uint64_t diagnostic_invalid_text;
    std::uint64_t diagnostic_pending;
    ::schema::SSpanReference diagnostics;
    ::schema::SSpanReference devices;
    ::schema::SSpanReference layers;
    ::schema::SSpanReference extensions;
    ::schema::SSpanReference queries;
    ::schema::SSpanReference associations;
};

}

#include <cstddef>

namespace rendering_audit_v1
{
static_assert(sizeof(VulkanAuditExtent3D) == 12u);
static_assert(alignof(VulkanAuditExtent3D) == 4u);
static_assert(offsetof(VulkanAuditExtent3D, width) == 0u);
static_assert(offsetof(VulkanAuditExtent3D, height) == 4u);
static_assert(offsetof(VulkanAuditExtent3D, depth) == 8u);
static_assert(sizeof(VulkanAuditPhysicalDeviceLimits) == 496u);
static_assert(alignof(VulkanAuditPhysicalDeviceLimits) == 8u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxImageDimension1D) == 0u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxImageDimension2D) == 4u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxImageDimension3D) == 8u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxImageDimensionCube) == 12u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxImageArrayLayers) == 16u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxTexelBufferElements) == 20u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxUniformBufferRange) == 24u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxStorageBufferRange) == 28u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxPushConstantsSize) == 32u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxMemoryAllocationCount) == 36u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxSamplerAllocationCount) == 40u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, bufferImageGranularity) == 48u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, sparseAddressSpaceSize) == 56u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxBoundDescriptorSets) == 64u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxPerStageDescriptorSamplers) == 68u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxPerStageDescriptorUniformBuffers) == 72u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxPerStageDescriptorStorageBuffers) == 76u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxPerStageDescriptorSampledImages) == 80u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxPerStageDescriptorStorageImages) == 84u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxPerStageDescriptorInputAttachments) == 88u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxPerStageResources) == 92u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxDescriptorSetSamplers) == 96u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxDescriptorSetUniformBuffers) == 100u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxDescriptorSetUniformBuffersDynamic) == 104u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxDescriptorSetStorageBuffers) == 108u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxDescriptorSetStorageBuffersDynamic) == 112u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxDescriptorSetSampledImages) == 116u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxDescriptorSetStorageImages) == 120u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxDescriptorSetInputAttachments) == 124u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxVertexInputAttributes) == 128u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxVertexInputBindings) == 132u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxVertexInputAttributeOffset) == 136u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxVertexInputBindingStride) == 140u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxVertexOutputComponents) == 144u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxTessellationGenerationLevel) == 148u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxTessellationPatchSize) == 152u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxTessellationControlPerVertexInputComponents) == 156u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxTessellationControlPerVertexOutputComponents) == 160u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxTessellationControlPerPatchOutputComponents) == 164u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxTessellationControlTotalOutputComponents) == 168u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxTessellationEvaluationInputComponents) == 172u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxTessellationEvaluationOutputComponents) == 176u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxGeometryShaderInvocations) == 180u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxGeometryInputComponents) == 184u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxGeometryOutputComponents) == 188u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxGeometryOutputVertices) == 192u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxGeometryTotalOutputComponents) == 196u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxFragmentInputComponents) == 200u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxFragmentOutputAttachments) == 204u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxFragmentDualSrcAttachments) == 208u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxFragmentCombinedOutputResources) == 212u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxComputeSharedMemorySize) == 216u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxComputeWorkGroupCount) == 220u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxComputeWorkGroupInvocations) == 232u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxComputeWorkGroupSize) == 236u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, subPixelPrecisionBits) == 248u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, subTexelPrecisionBits) == 252u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, mipmapPrecisionBits) == 256u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxDrawIndexedIndexValue) == 260u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxDrawIndirectCount) == 264u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxSamplerLodBias) == 268u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxSamplerAnisotropy) == 272u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxViewports) == 276u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxViewportDimensions) == 280u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, viewportBoundsRange) == 288u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, viewportSubPixelBits) == 296u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, minMemoryMapAlignment) == 304u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, minTexelBufferOffsetAlignment) == 312u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, minUniformBufferOffsetAlignment) == 320u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, minStorageBufferOffsetAlignment) == 328u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, minTexelOffset) == 336u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxTexelOffset) == 340u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, minTexelGatherOffset) == 344u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxTexelGatherOffset) == 348u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, minInterpolationOffset) == 352u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxInterpolationOffset) == 356u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, subPixelInterpolationOffsetBits) == 360u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxFramebufferWidth) == 364u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxFramebufferHeight) == 368u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxFramebufferLayers) == 372u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, framebufferColorSampleCounts) == 376u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, framebufferDepthSampleCounts) == 380u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, framebufferStencilSampleCounts) == 384u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, framebufferNoAttachmentsSampleCounts) == 388u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxColorAttachments) == 392u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, sampledImageColorSampleCounts) == 396u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, sampledImageIntegerSampleCounts) == 400u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, sampledImageDepthSampleCounts) == 404u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, sampledImageStencilSampleCounts) == 408u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, storageImageSampleCounts) == 412u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxSampleMaskWords) == 416u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, timestampComputeAndGraphics) == 420u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, timestampPeriod) == 424u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxClipDistances) == 428u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxCullDistances) == 432u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, maxCombinedClipAndCullDistances) == 436u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, discreteQueuePriorities) == 440u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, pointSizeRange) == 444u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, lineWidthRange) == 452u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, pointSizeGranularity) == 460u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, lineWidthGranularity) == 464u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, strictLines) == 468u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, standardSampleLocations) == 469u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, optimalBufferCopyOffsetAlignment) == 472u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, optimalBufferCopyRowPitchAlignment) == 480u);
static_assert(offsetof(VulkanAuditPhysicalDeviceLimits, nonCoherentAtomSize) == 488u);
static_assert(sizeof(VulkanAuditPhysicalDeviceSparseProperties) == 5u);
static_assert(alignof(VulkanAuditPhysicalDeviceSparseProperties) == 1u);
static_assert(offsetof(VulkanAuditPhysicalDeviceSparseProperties, residencyStandard2DBlockShape) == 0u);
static_assert(offsetof(VulkanAuditPhysicalDeviceSparseProperties, residencyStandard2DMultisampleBlockShape) == 1u);
static_assert(offsetof(VulkanAuditPhysicalDeviceSparseProperties, residencyStandard3DBlockShape) == 2u);
static_assert(offsetof(VulkanAuditPhysicalDeviceSparseProperties, residencyAlignedMipSize) == 3u);
static_assert(offsetof(VulkanAuditPhysicalDeviceSparseProperties, residencyNonResidentStrict) == 4u);
static_assert(sizeof(VulkanAuditPhysicalDeviceProperties) == 544u);
static_assert(alignof(VulkanAuditPhysicalDeviceProperties) == 8u);
static_assert(offsetof(VulkanAuditPhysicalDeviceProperties, apiVersion) == 0u);
static_assert(offsetof(VulkanAuditPhysicalDeviceProperties, driverVersion) == 4u);
static_assert(offsetof(VulkanAuditPhysicalDeviceProperties, vendorID) == 8u);
static_assert(offsetof(VulkanAuditPhysicalDeviceProperties, deviceID) == 12u);
static_assert(offsetof(VulkanAuditPhysicalDeviceProperties, deviceType) == 16u);
static_assert(offsetof(VulkanAuditPhysicalDeviceProperties, deviceName) == 20u);
static_assert(offsetof(VulkanAuditPhysicalDeviceProperties, pipelineCacheUUID) == 24u);
static_assert(offsetof(VulkanAuditPhysicalDeviceProperties, limits) == 40u);
static_assert(offsetof(VulkanAuditPhysicalDeviceProperties, sparseProperties) == 536u);
static_assert(sizeof(VulkanAuditPhysicalDeviceFeatures) == 55u);
static_assert(alignof(VulkanAuditPhysicalDeviceFeatures) == 1u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, robustBufferAccess) == 0u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, fullDrawIndexUint32) == 1u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, imageCubeArray) == 2u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, independentBlend) == 3u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, geometryShader) == 4u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, tessellationShader) == 5u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, sampleRateShading) == 6u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, dualSrcBlend) == 7u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, logicOp) == 8u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, multiDrawIndirect) == 9u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, drawIndirectFirstInstance) == 10u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, depthClamp) == 11u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, depthBiasClamp) == 12u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, fillModeNonSolid) == 13u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, depthBounds) == 14u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, wideLines) == 15u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, largePoints) == 16u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, alphaToOne) == 17u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, multiViewport) == 18u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, samplerAnisotropy) == 19u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, textureCompressionETC2) == 20u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, textureCompressionASTC_LDR) == 21u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, textureCompressionBC) == 22u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, occlusionQueryPrecise) == 23u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, pipelineStatisticsQuery) == 24u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, vertexPipelineStoresAndAtomics) == 25u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, fragmentStoresAndAtomics) == 26u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, shaderTessellationAndGeometryPointSize) == 27u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, shaderImageGatherExtended) == 28u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, shaderStorageImageExtendedFormats) == 29u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, shaderStorageImageMultisample) == 30u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, shaderStorageImageReadWithoutFormat) == 31u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, shaderStorageImageWriteWithoutFormat) == 32u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, shaderUniformBufferArrayDynamicIndexing) == 33u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, shaderSampledImageArrayDynamicIndexing) == 34u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, shaderStorageBufferArrayDynamicIndexing) == 35u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, shaderStorageImageArrayDynamicIndexing) == 36u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, shaderClipDistance) == 37u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, shaderCullDistance) == 38u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, shaderFloat64) == 39u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, shaderInt64) == 40u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, shaderInt16) == 41u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, shaderResourceResidency) == 42u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, shaderResourceMinLod) == 43u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, sparseBinding) == 44u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, sparseResidencyBuffer) == 45u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, sparseResidencyImage2D) == 46u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, sparseResidencyImage3D) == 47u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, sparseResidency2Samples) == 48u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, sparseResidency4Samples) == 49u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, sparseResidency8Samples) == 50u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, sparseResidency16Samples) == 51u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, sparseResidencyAliased) == 52u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, variableMultisampleRate) == 53u);
static_assert(offsetof(VulkanAuditPhysicalDeviceFeatures, inheritedQueries) == 54u);
static_assert(sizeof(VulkanAuditQueueFamilyProperties) == 24u);
static_assert(alignof(VulkanAuditQueueFamilyProperties) == 4u);
static_assert(offsetof(VulkanAuditQueueFamilyProperties, queueFlags) == 0u);
static_assert(offsetof(VulkanAuditQueueFamilyProperties, queueCount) == 4u);
static_assert(offsetof(VulkanAuditQueueFamilyProperties, timestampValidBits) == 8u);
static_assert(offsetof(VulkanAuditQueueFamilyProperties, minImageTransferGranularity) == 12u);
static_assert(sizeof(VulkanAuditMemoryHeap) == 16u);
static_assert(alignof(VulkanAuditMemoryHeap) == 8u);
static_assert(offsetof(VulkanAuditMemoryHeap, size) == 0u);
static_assert(offsetof(VulkanAuditMemoryHeap, flags) == 8u);
static_assert(sizeof(VulkanAuditMemoryType) == 8u);
static_assert(alignof(VulkanAuditMemoryType) == 4u);
static_assert(offsetof(VulkanAuditMemoryType, propertyFlags) == 0u);
static_assert(offsetof(VulkanAuditMemoryType, heapIndex) == 4u);
static_assert(sizeof(VulkanAuditConformanceVersion) == 4u);
static_assert(alignof(VulkanAuditConformanceVersion) == 1u);
static_assert(offsetof(VulkanAuditConformanceVersion, major) == 0u);
static_assert(offsetof(VulkanAuditConformanceVersion, minor) == 1u);
static_assert(offsetof(VulkanAuditConformanceVersion, subminor) == 2u);
static_assert(offsetof(VulkanAuditConformanceVersion, patch) == 3u);
static_assert(sizeof(VulkanAuditPhysicalDeviceIDProperties) == 48u);
static_assert(alignof(VulkanAuditPhysicalDeviceIDProperties) == 4u);
static_assert(offsetof(VulkanAuditPhysicalDeviceIDProperties, deviceUUID) == 0u);
static_assert(offsetof(VulkanAuditPhysicalDeviceIDProperties, driverUUID) == 16u);
static_assert(offsetof(VulkanAuditPhysicalDeviceIDProperties, deviceLUID) == 32u);
static_assert(offsetof(VulkanAuditPhysicalDeviceIDProperties, deviceNodeMask) == 40u);
static_assert(offsetof(VulkanAuditPhysicalDeviceIDProperties, deviceLUIDValid) == 44u);
static_assert(sizeof(VulkanAuditPhysicalDeviceDrmPropertiesEXT) == 40u);
static_assert(alignof(VulkanAuditPhysicalDeviceDrmPropertiesEXT) == 8u);
static_assert(offsetof(VulkanAuditPhysicalDeviceDrmPropertiesEXT, hasPrimary) == 0u);
static_assert(offsetof(VulkanAuditPhysicalDeviceDrmPropertiesEXT, hasRender) == 1u);
static_assert(offsetof(VulkanAuditPhysicalDeviceDrmPropertiesEXT, primaryMajor) == 8u);
static_assert(offsetof(VulkanAuditPhysicalDeviceDrmPropertiesEXT, primaryMinor) == 16u);
static_assert(offsetof(VulkanAuditPhysicalDeviceDrmPropertiesEXT, renderMajor) == 24u);
static_assert(offsetof(VulkanAuditPhysicalDeviceDrmPropertiesEXT, renderMinor) == 32u);
static_assert(sizeof(VulkanAuditPhysicalDevicePCIBusInfoPropertiesEXT) == 16u);
static_assert(alignof(VulkanAuditPhysicalDevicePCIBusInfoPropertiesEXT) == 4u);
static_assert(offsetof(VulkanAuditPhysicalDevicePCIBusInfoPropertiesEXT, pciDomain) == 0u);
static_assert(offsetof(VulkanAuditPhysicalDevicePCIBusInfoPropertiesEXT, pciBus) == 4u);
static_assert(offsetof(VulkanAuditPhysicalDevicePCIBusInfoPropertiesEXT, pciDevice) == 8u);
static_assert(offsetof(VulkanAuditPhysicalDevicePCIBusInfoPropertiesEXT, pciFunction) == 12u);
static_assert(sizeof(VulkanAuditPhysicalDeviceDriverProperties) == 16u);
static_assert(alignof(VulkanAuditPhysicalDeviceDriverProperties) == 4u);
static_assert(offsetof(VulkanAuditPhysicalDeviceDriverProperties, driverID) == 0u);
static_assert(offsetof(VulkanAuditPhysicalDeviceDriverProperties, driverName) == 4u);
static_assert(offsetof(VulkanAuditPhysicalDeviceDriverProperties, driverInfo) == 8u);
static_assert(offsetof(VulkanAuditPhysicalDeviceDriverProperties, conformanceVersion) == 12u);
static_assert(sizeof(VulkanAuditFormatProperties) == 12u);
static_assert(alignof(VulkanAuditFormatProperties) == 4u);
static_assert(offsetof(VulkanAuditFormatProperties, linearTilingFeatures) == 0u);
static_assert(offsetof(VulkanAuditFormatProperties, optimalTilingFeatures) == 4u);
static_assert(offsetof(VulkanAuditFormatProperties, bufferFeatures) == 8u);
static_assert(sizeof(VulkanAuditBounds) == 28u);
static_assert(alignof(VulkanAuditBounds) == 4u);
static_assert(offsetof(VulkanAuditBounds, attempts) == 0u);
static_assert(offsetof(VulkanAuditBounds, devices) == 4u);
static_assert(offsetof(VulkanAuditBounds, queues) == 8u);
static_assert(offsetof(VulkanAuditBounds, layers) == 12u);
static_assert(offsetof(VulkanAuditBounds, extensions) == 16u);
static_assert(offsetof(VulkanAuditBounds, aggregate_extensions) == 20u);
static_assert(offsetof(VulkanAuditBounds, calls) == 24u);
static_assert(sizeof(VulkanAuditDiagnostic) == 20u);
static_assert(alignof(VulkanAuditDiagnostic) == 4u);
static_assert(offsetof(VulkanAuditDiagnostic, severity) == 0u);
static_assert(offsetof(VulkanAuditDiagnostic, type) == 4u);
static_assert(offsetof(VulkanAuditDiagnostic, id) == 8u);
static_assert(offsetof(VulkanAuditDiagnostic, name) == 12u);
static_assert(offsetof(VulkanAuditDiagnostic, text) == 16u);
static_assert(sizeof(VulkanAuditLayer) == 20u);
static_assert(alignof(VulkanAuditLayer) == 4u);
static_assert(offsetof(VulkanAuditLayer, name) == 0u);
static_assert(offsetof(VulkanAuditLayer, description) == 4u);
static_assert(offsetof(VulkanAuditLayer, spec_version) == 8u);
static_assert(offsetof(VulkanAuditLayer, implementation_version) == 12u);
static_assert(offsetof(VulkanAuditLayer, enabled) == 16u);
static_assert(sizeof(VulkanAuditExtension) == 20u);
static_assert(alignof(VulkanAuditExtension) == 4u);
static_assert(offsetof(VulkanAuditExtension, device) == 0u);
static_assert(offsetof(VulkanAuditExtension, source) == 4u);
static_assert(offsetof(VulkanAuditExtension, name) == 8u);
static_assert(offsetof(VulkanAuditExtension, spec_version) == 12u);
static_assert(offsetof(VulkanAuditExtension, enabled_instance) == 16u);
static_assert(sizeof(VulkanAuditFormat) == 16u);
static_assert(alignof(VulkanAuditFormat) == 4u);
static_assert(offsetof(VulkanAuditFormat, format) == 0u);
static_assert(offsetof(VulkanAuditFormat, properties) == 4u);
static_assert(sizeof(VulkanAuditQuery) == 56u);
static_assert(alignof(VulkanAuditQuery) == 8u);
static_assert(offsetof(VulkanAuditQuery, subject) == 0u);
static_assert(offsetof(VulkanAuditQuery, kind) == 4u);
static_assert(offsetof(VulkanAuditQuery, status) == 8u);
static_assert(offsetof(VulkanAuditQuery, path) == 12u);
static_assert(offsetof(VulkanAuditQuery, has_vk_result) == 16u);
static_assert(offsetof(VulkanAuditQuery, vk_result) == 20u);
static_assert(offsetof(VulkanAuditQuery, limit) == 24u);
static_assert(offsetof(VulkanAuditQuery, requested) == 32u);
static_assert(offsetof(VulkanAuditQuery, allowed) == 40u);
static_assert(offsetof(VulkanAuditQuery, diagnostic) == 48u);
static_assert(sizeof(VulkanAuditAssociation) == 24u);
static_assert(alignof(VulkanAuditAssociation) == 4u);
static_assert(offsetof(VulkanAuditAssociation, device) == 0u);
static_assert(offsetof(VulkanAuditAssociation, platform_adapter) == 4u);
static_assert(offsetof(VulkanAuditAssociation, match) == 8u);
static_assert(offsetof(VulkanAuditAssociation, luid) == 12u);
static_assert(offsetof(VulkanAuditAssociation, node_mask) == 20u);
static_assert(sizeof(VulkanAuditDevice) == 248u);
static_assert(alignof(VulkanAuditDevice) == 8u);
static_assert(offsetof(VulkanAuditDevice, id) == 0u);
static_assert(offsetof(VulkanAuditDevice, effective_api) == 4u);
static_assert(offsetof(VulkanAuditDevice, baseline) == 8u);
static_assert(offsetof(VulkanAuditDevice, properties) == 12u);
static_assert(offsetof(VulkanAuditDevice, features) == 24u);
static_assert(offsetof(VulkanAuditDevice, identity_queried) == 36u);
static_assert(offsetof(VulkanAuditDevice, identity) == 40u);
static_assert(offsetof(VulkanAuditDevice, drm_queried) == 88u);
static_assert(offsetof(VulkanAuditDevice, drm) == 96u);
static_assert(offsetof(VulkanAuditDevice, pci_queried) == 136u);
static_assert(offsetof(VulkanAuditDevice, pci) == 140u);
static_assert(offsetof(VulkanAuditDevice, driver_queried) == 156u);
static_assert(offsetof(VulkanAuditDevice, driver) == 160u);
static_assert(offsetof(VulkanAuditDevice, maintenance_queried) == 176u);
static_assert(offsetof(VulkanAuditDevice, maintenance) == 177u);
static_assert(offsetof(VulkanAuditDevice, khr_maintenance) == 178u);
static_assert(offsetof(VulkanAuditDevice, ext_maintenance) == 179u);
static_assert(offsetof(VulkanAuditDevice, swapchain) == 180u);
static_assert(offsetof(VulkanAuditDevice, khr_dependencies) == 181u);
static_assert(offsetof(VulkanAuditDevice, ext_dependencies) == 182u);
static_assert(offsetof(VulkanAuditDevice, google_hlsl) == 183u);
static_assert(offsetof(VulkanAuditDevice, google_user_type) == 184u);
static_assert(offsetof(VulkanAuditDevice, non_semantic) == 185u);
static_assert(offsetof(VulkanAuditDevice, spirv14) == 186u);
static_assert(offsetof(VulkanAuditDevice, float_controls) == 187u);
static_assert(offsetof(VulkanAuditDevice, queues) == 188u);
static_assert(offsetof(VulkanAuditDevice, memory_heaps) == 200u);
static_assert(offsetof(VulkanAuditDevice, memory_types) == 212u);
static_assert(offsetof(VulkanAuditDevice, extensions) == 224u);
static_assert(offsetof(VulkanAuditDevice, formats) == 236u);
static_assert(sizeof(RenderingAuditHeader) == 320u);
static_assert(alignof(RenderingAuditHeader) == 8u);
static_assert(offsetof(RenderingAuditHeader, version) == 0u);
static_assert(offsetof(RenderingAuditHeader, profile) == 4u);
static_assert(offsetof(RenderingAuditHeader, owner) == 8u);
static_assert(offsetof(RenderingAuditHeader, capture) == 16u);
static_assert(offsetof(RenderingAuditHeader, begin_ns) == 24u);
static_assert(offsetof(RenderingAuditHeader, end_ns) == 32u);
static_assert(offsetof(RenderingAuditHeader, clock) == 40u);
static_assert(offsetof(RenderingAuditHeader, inventory_complete) == 44u);
static_assert(offsetof(RenderingAuditHeader, platform_status) == 48u);
static_assert(offsetof(RenderingAuditHeader, platform_provider) == 56u);
static_assert(offsetof(RenderingAuditHeader, platform_capture) == 64u);
static_assert(offsetof(RenderingAuditHeader, platform_revision) == 72u);
static_assert(offsetof(RenderingAuditHeader, platform_service_status) == 80u);
static_assert(offsetof(RenderingAuditHeader, platform_last_update) == 84u);
static_assert(offsetof(RenderingAuditHeader, platform_failure_stage) == 88u);
static_assert(offsetof(RenderingAuditHeader, platform_failure_reason) == 92u);
static_assert(offsetof(RenderingAuditHeader, platform_error_domain) == 96u);
static_assert(offsetof(RenderingAuditHeader, platform_native_error) == 100u);
static_assert(offsetof(RenderingAuditHeader, platform_in_progress) == 104u);
static_assert(offsetof(RenderingAuditHeader, platform_completed_capture) == 112u);
static_assert(offsetof(RenderingAuditHeader, loader_api) == 120u);
static_assert(offsetof(RenderingAuditHeader, instance_api) == 124u);
static_assert(offsetof(RenderingAuditHeader, application_ceiling) == 128u);
static_assert(offsetof(RenderingAuditHeader, instance_profile) == 132u);
static_assert(offsetof(RenderingAuditHeader, validation_mode) == 136u);
static_assert(offsetof(RenderingAuditHeader, enabled_khr) == 140u);
static_assert(offsetof(RenderingAuditHeader, enabled_ext) == 141u);
static_assert(offsetof(RenderingAuditHeader, native_calls) == 144u);
static_assert(offsetof(RenderingAuditHeader, bounds) == 148u);
static_assert(offsetof(RenderingAuditHeader, library_name) == 176u);
static_assert(offsetof(RenderingAuditHeader, library_path) == 180u);
static_assert(offsetof(RenderingAuditHeader, bootstrap_calls) == 184u);
static_assert(offsetof(RenderingAuditHeader, layer_attempts) == 188u);
static_assert(offsetof(RenderingAuditHeader, global_attempts) == 192u);
static_assert(offsetof(RenderingAuditHeader, validation_attempts) == 196u);
static_assert(offsetof(RenderingAuditHeader, diagnostic_total) == 200u);
static_assert(offsetof(RenderingAuditHeader, diagnostic_errors) == 208u);
static_assert(offsetof(RenderingAuditHeader, diagnostic_truncated) == 216u);
static_assert(offsetof(RenderingAuditHeader, diagnostic_dropped) == 224u);
static_assert(offsetof(RenderingAuditHeader, diagnostic_invalid_text) == 232u);
static_assert(offsetof(RenderingAuditHeader, diagnostic_pending) == 240u);
static_assert(offsetof(RenderingAuditHeader, diagnostics) == 248u);
static_assert(offsetof(RenderingAuditHeader, devices) == 260u);
static_assert(offsetof(RenderingAuditHeader, layers) == 272u);
static_assert(offsetof(RenderingAuditHeader, extensions) == 284u);
static_assert(offsetof(RenderingAuditHeader, queries) == 296u);
static_assert(offsetof(RenderingAuditHeader, associations) == 308u);
}
