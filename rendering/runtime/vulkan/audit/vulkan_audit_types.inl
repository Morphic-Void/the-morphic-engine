// Fixed version-1 Rendering audit declarations. Regenerate with tools/generate_vulkan_audit_schema.py.
R"schema({
  "types": {
    "enumerations": {
      "RenderingAuditProfile": {
        "storage": "u32",
        "values": {
          "vulkan_device_audit_v1": 1
        }
      },
      "RenderingAuditClock": {
        "storage": "u32",
        "values": {
          "system_awake_ns": 1
        }
      },
      "VulkanAuditQueryStatus": {
        "storage": "u32",
        "values": {
          "success": 1,
          "unsupported": 2,
          "unavailable": 3,
          "not_requested": 4,
          "failed": 5,
          "limited": 6
        }
      },
      "VulkanAuditQueryKind": {
        "storage": "u32",
        "values": {
          "bootstrap": 1,
          "devices": 2,
          "properties": 3,
          "features": 4,
          "identity": 5,
          "driver": 6,
          "maintenance": 7,
          "queues": 8,
          "memory": 9,
          "extensions": 10,
          "formats": 11,
          "shaders": 12,
          "surface": 13,
          "image": 14,
          "budget": 15
        }
      },
      "VulkanAuditQueryPath": {
        "storage": "u32",
        "values": {
          "none": 0,
          "legacy": 1,
          "core11": 2,
          "core12": 3,
          "core13": 4,
          "khr": 5,
          "ext": 6,
          "observation": 7
        }
      }
    },
    "structures": {
      "VulkanAuditExtent3D": {
        "members": [
          {
            "width": {
              "type": "u32"
            }
          },
          {
            "height": {
              "type": "u32"
            }
          },
          {
            "depth": {
              "type": "u32"
            }
          }
        ]
      },
      "VulkanAuditPhysicalDeviceLimits": {
        "members": [
          {
            "maxImageDimension1D": {
              "type": "u32"
            }
          },
          {
            "maxImageDimension2D": {
              "type": "u32"
            }
          },
          {
            "maxImageDimension3D": {
              "type": "u32"
            }
          },
          {
            "maxImageDimensionCube": {
              "type": "u32"
            }
          },
          {
            "maxImageArrayLayers": {
              "type": "u32"
            }
          },
          {
            "maxTexelBufferElements": {
              "type": "u32"
            }
          },
          {
            "maxUniformBufferRange": {
              "type": "u32"
            }
          },
          {
            "maxStorageBufferRange": {
              "type": "u32"
            }
          },
          {
            "maxPushConstantsSize": {
              "type": "u32"
            }
          },
          {
            "maxMemoryAllocationCount": {
              "type": "u32"
            }
          },
          {
            "maxSamplerAllocationCount": {
              "type": "u32"
            }
          },
          {
            "bufferImageGranularity": {
              "type": "u64"
            }
          },
          {
            "sparseAddressSpaceSize": {
              "type": "u64"
            }
          },
          {
            "maxBoundDescriptorSets": {
              "type": "u32"
            }
          },
          {
            "maxPerStageDescriptorSamplers": {
              "type": "u32"
            }
          },
          {
            "maxPerStageDescriptorUniformBuffers": {
              "type": "u32"
            }
          },
          {
            "maxPerStageDescriptorStorageBuffers": {
              "type": "u32"
            }
          },
          {
            "maxPerStageDescriptorSampledImages": {
              "type": "u32"
            }
          },
          {
            "maxPerStageDescriptorStorageImages": {
              "type": "u32"
            }
          },
          {
            "maxPerStageDescriptorInputAttachments": {
              "type": "u32"
            }
          },
          {
            "maxPerStageResources": {
              "type": "u32"
            }
          },
          {
            "maxDescriptorSetSamplers": {
              "type": "u32"
            }
          },
          {
            "maxDescriptorSetUniformBuffers": {
              "type": "u32"
            }
          },
          {
            "maxDescriptorSetUniformBuffersDynamic": {
              "type": "u32"
            }
          },
          {
            "maxDescriptorSetStorageBuffers": {
              "type": "u32"
            }
          },
          {
            "maxDescriptorSetStorageBuffersDynamic": {
              "type": "u32"
            }
          },
          {
            "maxDescriptorSetSampledImages": {
              "type": "u32"
            }
          },
          {
            "maxDescriptorSetStorageImages": {
              "type": "u32"
            }
          },
          {
            "maxDescriptorSetInputAttachments": {
              "type": "u32"
            }
          },
          {
            "maxVertexInputAttributes": {
              "type": "u32"
            }
          },
          {
            "maxVertexInputBindings": {
              "type": "u32"
            }
          },
          {
            "maxVertexInputAttributeOffset": {
              "type": "u32"
            }
          },
          {
            "maxVertexInputBindingStride": {
              "type": "u32"
            }
          },
          {
            "maxVertexOutputComponents": {
              "type": "u32"
            }
          },
          {
            "maxTessellationGenerationLevel": {
              "type": "u32"
            }
          },
          {
            "maxTessellationPatchSize": {
              "type": "u32"
            }
          },
          {
            "maxTessellationControlPerVertexInputComponents": {
              "type": "u32"
            }
          },
          {
            "maxTessellationControlPerVertexOutputComponents": {
              "type": "u32"
            }
          },
          {
            "maxTessellationControlPerPatchOutputComponents": {
              "type": "u32"
            }
          },
          {
            "maxTessellationControlTotalOutputComponents": {
              "type": "u32"
            }
          },
          {
            "maxTessellationEvaluationInputComponents": {
              "type": "u32"
            }
          },
          {
            "maxTessellationEvaluationOutputComponents": {
              "type": "u32"
            }
          },
          {
            "maxGeometryShaderInvocations": {
              "type": "u32"
            }
          },
          {
            "maxGeometryInputComponents": {
              "type": "u32"
            }
          },
          {
            "maxGeometryOutputComponents": {
              "type": "u32"
            }
          },
          {
            "maxGeometryOutputVertices": {
              "type": "u32"
            }
          },
          {
            "maxGeometryTotalOutputComponents": {
              "type": "u32"
            }
          },
          {
            "maxFragmentInputComponents": {
              "type": "u32"
            }
          },
          {
            "maxFragmentOutputAttachments": {
              "type": "u32"
            }
          },
          {
            "maxFragmentDualSrcAttachments": {
              "type": "u32"
            }
          },
          {
            "maxFragmentCombinedOutputResources": {
              "type": "u32"
            }
          },
          {
            "maxComputeSharedMemorySize": {
              "type": "u32"
            }
          },
          {
            "maxComputeWorkGroupCount": {
              "type": {
                "element": "u32",
                "count": 3
              }
            }
          },
          {
            "maxComputeWorkGroupInvocations": {
              "type": "u32"
            }
          },
          {
            "maxComputeWorkGroupSize": {
    )schema"
R"schema(          "type": {
                "element": "u32",
                "count": 3
              }
            }
          },
          {
            "subPixelPrecisionBits": {
              "type": "u32"
            }
          },
          {
            "subTexelPrecisionBits": {
              "type": "u32"
            }
          },
          {
            "mipmapPrecisionBits": {
              "type": "u32"
            }
          },
          {
            "maxDrawIndexedIndexValue": {
              "type": "u32"
            }
          },
          {
            "maxDrawIndirectCount": {
              "type": "u32"
            }
          },
          {
            "maxSamplerLodBias": {
              "type": "f32"
            }
          },
          {
            "maxSamplerAnisotropy": {
              "type": "f32"
            }
          },
          {
            "maxViewports": {
              "type": "u32"
            }
          },
          {
            "maxViewportDimensions": {
              "type": {
                "element": "u32",
                "count": 2
              }
            }
          },
          {
            "viewportBoundsRange": {
              "type": {
                "element": "f32",
                "count": 2
              }
            }
          },
          {
            "viewportSubPixelBits": {
              "type": "u32"
            }
          },
          {
            "minMemoryMapAlignment": {
              "type": "u64"
            }
          },
          {
            "minTexelBufferOffsetAlignment": {
              "type": "u64"
            }
          },
          {
            "minUniformBufferOffsetAlignment": {
              "type": "u64"
            }
          },
          {
            "minStorageBufferOffsetAlignment": {
              "type": "u64"
            }
          },
          {
            "minTexelOffset": {
              "type": "i32"
            }
          },
          {
            "maxTexelOffset": {
              "type": "u32"
            }
          },
          {
            "minTexelGatherOffset": {
              "type": "i32"
            }
          },
          {
            "maxTexelGatherOffset": {
              "type": "u32"
            }
          },
          {
            "minInterpolationOffset": {
              "type": "f32"
            }
          },
          {
            "maxInterpolationOffset": {
              "type": "f32"
            }
          },
          {
            "subPixelInterpolationOffsetBits": {
              "type": "u32"
            }
          },
          {
            "maxFramebufferWidth": {
              "type": "u32"
            }
          },
          {
            "maxFramebufferHeight": {
              "type": "u32"
            }
          },
          {
            "maxFramebufferLayers": {
              "type": "u32"
            }
          },
          {
            "framebufferColorSampleCounts": {
              "type": "u32"
            }
          },
          {
            "framebufferDepthSampleCounts": {
              "type": "u32"
            }
          },
          {
            "framebufferStencilSampleCounts": {
              "type": "u32"
            }
          },
          {
            "framebufferNoAttachmentsSampleCounts": {
              "type": "u32"
            }
          },
          {
            "maxColorAttachments": {
              "type": "u32"
            }
          },
          {
            "sampledImageColorSampleCounts": {
              "type": "u32"
            }
          },
          {
            "sampledImageIntegerSampleCounts": {
              "type": "u32"
            }
          },
          {
            "sampledImageDepthSampleCounts": {
              "type": "u32"
            }
          },
          {
            "sampledImageStencilSampleCounts": {
              "type": "u32"
            }
          },
          {
            "storageImageSampleCounts": {
              "type": "u32"
            }
          },
          {
            "maxSampleMaskWords": {
              "type": "u32"
            }
          },
          {
            "timestampComputeAndGraphics": {
              "type": "b8"
            }
          },
          {
            "timestampPeriod": {
              "type": "f32"
            }
          },
          {
            "maxClipDistances": {
              "type": "u32"
            }
          },
          {
            "maxCullDistances": {
              "type": "u32"
            }
          },
          {
            "maxCombinedClipAndCullDistances": {
              "type": "u32"
            }
          },
          {
            "discreteQueuePriorities": {
              "type": "u32"
            }
          },
          {
            "pointSizeRange": {
              "type": {
                "element": "f32",
                "count": 2
              }
            }
          },
          {
            "lineWidthRange": {
              "type": {
                "element": "f32",
                "count": 2
              }
            }
          },
          {
            "pointSizeGranularity": {
              "type": "f32"
            }
          },
          {
            "lineWidthGranularity": {
              "type": "f32"
            }
          },
          {
            "strictLines": {
              "type": "b8"
            }
          },
          {
            "standardSampleLocations": {
              "type": "b8"
            }
          },
          {
            "optimalBufferCopyOffsetAlignment": {
              "type": "u64"
            }
          },
          {
            "optimalBufferCopyRowPitchAlignment": {
              "type": "u64"
            }
          },
          {
            "nonCoherentAtomSize": {
              "type": "u64"
            }
          }
        ]
      },
      "VulkanAuditPhysicalDeviceSparseProperties": {
        "members": [
          {
            "residencyStandard2DBlockShape": {
              "type": "b8"
            }
          },
          {
            "residencyStandard2DMultisampleBlockShape": {
              "type": "b8"
            }
          },
          {
            "residencyStandard3DBlockShape": {
              "type": "b8"
            }
          },
          {
            "residencyAlignedMipSize": {
              "type": "b8"
            }
          },
          {
            "residencyNonResidentStrict": {
              "type": "b8"
            }
          }
        ]
      },
      "VulkanAuditPhysicalDeviceProperties": {
        "members": [
          {
            "apiVersion": {
              "type": "u32"
            }
          },
          {
            "driverVersion": {
              "type": "u32"
            }
          },
          {
            "vendorID": {
              "type": "u32"
            }
          },
          {
            "deviceID": {
              "type": "u32"
            }
          },
          {
            "deviceType": {
              "type": "u32"
            }
          },
          {
            "deviceName": {
              "type": {
                "kind": "text"
              }
            }
          },
          {
            "pipelineCacheUUID": {
              "type": {
                "element": "u8",
                "count": 16
              }
            }
          },
          {
            "limits": {
              "type": "VulkanAuditPhysicalDeviceLimits"
            }
          },
          {
            "sparseProperties": {
              "type": "VulkanAuditPhysicalDeviceSparseProperties"
            }
          }
        ]
      },
      "VulkanAuditPhysicalDeviceFeatures": {
        "members": [
          {
            "robustBufferAccess": {
              "type": "b8"
            }
          },
          {
            "fullDrawIndexUint32": {
              "type": "b8"
            }
          },
          {
            "im)schema"
R"schema(ageCubeArray": {
              "type": "b8"
            }
          },
          {
            "independentBlend": {
              "type": "b8"
            }
          },
          {
            "geometryShader": {
              "type": "b8"
            }
          },
          {
            "tessellationShader": {
              "type": "b8"
            }
          },
          {
            "sampleRateShading": {
              "type": "b8"
            }
          },
          {
            "dualSrcBlend": {
              "type": "b8"
            }
          },
          {
            "logicOp": {
              "type": "b8"
            }
          },
          {
            "multiDrawIndirect": {
              "type": "b8"
            }
          },
          {
            "drawIndirectFirstInstance": {
              "type": "b8"
            }
          },
          {
            "depthClamp": {
              "type": "b8"
            }
          },
          {
            "depthBiasClamp": {
              "type": "b8"
            }
          },
          {
            "fillModeNonSolid": {
              "type": "b8"
            }
          },
          {
            "depthBounds": {
              "type": "b8"
            }
          },
          {
            "wideLines": {
              "type": "b8"
            }
          },
          {
            "largePoints": {
              "type": "b8"
            }
          },
          {
            "alphaToOne": {
              "type": "b8"
            }
          },
          {
            "multiViewport": {
              "type": "b8"
            }
          },
          {
            "samplerAnisotropy": {
              "type": "b8"
            }
          },
          {
            "textureCompressionETC2": {
              "type": "b8"
            }
          },
          {
            "textureCompressionASTC_LDR": {
              "type": "b8"
            }
          },
          {
            "textureCompressionBC": {
              "type": "b8"
            }
          },
          {
            "occlusionQueryPrecise": {
              "type": "b8"
            }
          },
          {
            "pipelineStatisticsQuery": {
              "type": "b8"
            }
          },
          {
            "vertexPipelineStoresAndAtomics": {
              "type": "b8"
            }
          },
          {
            "fragmentStoresAndAtomics": {
              "type": "b8"
            }
          },
          {
            "shaderTessellationAndGeometryPointSize": {
              "type": "b8"
            }
          },
          {
            "shaderImageGatherExtended": {
              "type": "b8"
            }
          },
          {
            "shaderStorageImageExtendedFormats": {
              "type": "b8"
            }
          },
          {
            "shaderStorageImageMultisample": {
              "type": "b8"
            }
          },
          {
            "shaderStorageImageReadWithoutFormat": {
              "type": "b8"
            }
          },
          {
            "shaderStorageImageWriteWithoutFormat": {
              "type": "b8"
            }
          },
          {
            "shaderUniformBufferArrayDynamicIndexing": {
              "type": "b8"
            }
          },
          {
            "shaderSampledImageArrayDynamicIndexing": {
              "type": "b8"
            }
          },
          {
            "shaderStorageBufferArrayDynamicIndexing": {
              "type": "b8"
            }
          },
          {
            "shaderStorageImageArrayDynamicIndexing": {
              "type": "b8"
            }
          },
          {
            "shaderClipDistance": {
              "type": "b8"
            }
          },
          {
            "shaderCullDistance": {
              "type": "b8"
            }
          },
          {
            "shaderFloat64": {
              "type": "b8"
            }
          },
          {
            "shaderInt64": {
              "type": "b8"
            }
          },
          {
            "shaderInt16": {
              "type": "b8"
            }
          },
          {
            "shaderResourceResidency": {
              "type": "b8"
            }
          },
          {
            "shaderResourceMinLod": {
              "type": "b8"
            }
          },
          {
            "sparseBinding": {
              "type": "b8"
            }
          },
          {
            "sparseResidencyBuffer": {
              "type": "b8"
            }
          },
          {
            "sparseResidencyImage2D": {
              "type": "b8"
            }
          },
          {
            "sparseResidencyImage3D": {
              "type": "b8"
            }
          },
          {
            "sparseResidency2Samples": {
              "type": "b8"
            }
          },
          {
            "sparseResidency4Samples": {
              "type": "b8"
            }
          },
          {
            "sparseResidency8Samples": {
              "type": "b8"
            }
          },
          {
            "sparseResidency16Samples": {
              "type": "b8"
            }
          },
          {
            "sparseResidencyAliased": {
              "type": "b8"
            }
          },
          {
            "variableMultisampleRate": {
              "type": "b8"
            }
          },
          {
            "inheritedQueries": {
              "type": "b8"
            }
          }
        ]
      },
      "VulkanAuditQueueFamilyProperties": {
        "members": [
          {
            "queueFlags": {
              "type": "u32"
            }
          },
          {
            "queueCount": {
              "type": "u32"
            }
          },
          {
            "timestampValidBits": {
              "type": "u32"
            }
          },
          {
            "minImageTransferGranularity": {
              "type": "VulkanAuditExtent3D"
            }
          }
        ]
      },
      "VulkanAuditMemoryHeap": {
        "members": [
          {
            "size": {
              "type": "u64"
            }
          },
          {
            "flags": {
              "type": "u32"
            }
          }
        ]
      },
      "VulkanAuditMemoryType": {
        "members": [
          {
            "propertyFlags": {
              "type": "u32"
            }
          },
          {
            "heapIndex": {
              "type": "u32"
            }
          }
        ]
      },
      "VulkanAuditConformanceVersion": {
        "members": [
          {
            "major": {
              "type": "u8"
            }
          },
          {
            "minor": {
              "type": "u8"
            }
          },
          {
            "subminor": {
              "type": "u8"
            }
          },
          {
            "patch": {
              "type": "u8"
            }
          }
        ]
      },
      "VulkanAuditPhysicalDeviceIDProperties": {
        "members": [
          {
            "deviceUUID": {
              "type": {
                "element": "u8",
                "count": 16
              }
            }
          },
          {
            "driverUUID": {
              "type": {
                "element": "u8",
                "count": 16
              }
            }
          },
          {
            "deviceLUID": {
              "type": {
                "element": "u8",
                "count": 8
              }
            }
          },
          {
            "deviceNodeMask": {
              "type": "u32"
            }
          },
          {
            "deviceLUIDValid": {
              "type": "b8"
            }
          }
        ]
      },
      "VulkanAuditPhysicalDeviceDrmPropertiesEXT": {
        "members": [
          {
            "hasPrimary": {
              "type": "b8"
            }
          },
          {
            "hasR)schema"
R"schema(ender": {
              "type": "b8"
            }
          },
          {
            "primaryMajor": {
              "type": "i64"
            }
          },
          {
            "primaryMinor": {
              "type": "i64"
            }
          },
          {
            "renderMajor": {
              "type": "i64"
            }
          },
          {
            "renderMinor": {
              "type": "i64"
            }
          }
        ]
      },
      "VulkanAuditPhysicalDevicePCIBusInfoPropertiesEXT": {
        "members": [
          {
            "pciDomain": {
              "type": "u32"
            }
          },
          {
            "pciBus": {
              "type": "u32"
            }
          },
          {
            "pciDevice": {
              "type": "u32"
            }
          },
          {
            "pciFunction": {
              "type": "u32"
            }
          }
        ]
      },
      "VulkanAuditPhysicalDeviceDriverProperties": {
        "members": [
          {
            "driverID": {
              "type": "u32"
            }
          },
          {
            "driverName": {
              "type": {
                "kind": "text"
              }
            }
          },
          {
            "driverInfo": {
              "type": {
                "kind": "text"
              }
            }
          },
          {
            "conformanceVersion": {
              "type": "VulkanAuditConformanceVersion"
            }
          }
        ]
      },
      "VulkanAuditFormatProperties": {
        "members": [
          {
            "linearTilingFeatures": {
              "type": "u32"
            }
          },
          {
            "optimalTilingFeatures": {
              "type": "u32"
            }
          },
          {
            "bufferFeatures": {
              "type": "u32"
            }
          }
        ]
      },
      "VulkanAuditBounds": {
        "members": [
          {
            "attempts": {
              "type": "u32"
            }
          },
          {
            "devices": {
              "type": "u32"
            }
          },
          {
            "queues": {
              "type": "u32"
            }
          },
          {
            "layers": {
              "type": "u32"
            }
          },
          {
            "extensions": {
              "type": "u32"
            }
          },
          {
            "aggregate_extensions": {
              "type": "u32"
            }
          },
          {
            "calls": {
              "type": "u32"
            }
          }
        ]
      },
      "VulkanAuditDiagnostic": {
        "members": [
          {
            "severity": {
              "type": "u32"
            }
          },
          {
            "type": {
              "type": "u32"
            }
          },
          {
            "id": {
              "type": "i32"
            }
          },
          {
            "name": {
              "type": {
                "kind": "text"
              }
            }
          },
          {
            "text": {
              "type": {
                "kind": "text"
              }
            }
          }
        ]
      },
      "VulkanAuditLayer": {
        "members": [
          {
            "name": {
              "type": {
                "kind": "text"
              }
            }
          },
          {
            "description": {
              "type": {
                "kind": "text"
              }
            }
          },
          {
            "spec_version": {
              "type": "u32"
            }
          },
          {
            "implementation_version": {
              "type": "u32"
            }
          },
          {
            "enabled": {
              "type": "b8"
            }
          }
        ]
      },
      "VulkanAuditExtension": {
        "members": [
          {
            "device": {
              "type": "u32"
            }
          },
          {
            "source": {
              "type": "u32"
            }
          },
          {
            "name": {
              "type": {
                "kind": "text"
              }
            }
          },
          {
            "spec_version": {
              "type": "u32"
            }
          },
          {
            "enabled_instance": {
              "type": "b8"
            }
          }
        ]
      },
      "VulkanAuditFormat": {
        "members": [
          {
            "format": {
              "type": "u32"
            }
          },
          {
            "properties": {
              "type": "VulkanAuditFormatProperties"
            }
          }
        ]
      },
      "VulkanAuditQuery": {
        "members": [
          {
            "subject": {
              "type": "u32"
            }
          },
          {
            "kind": {
              "type": "VulkanAuditQueryKind"
            }
          },
          {
            "status": {
              "type": "VulkanAuditQueryStatus"
            }
          },
          {
            "path": {
              "type": "VulkanAuditQueryPath"
            }
          },
          {
            "has_vk_result": {
              "type": "b8"
            }
          },
          {
            "vk_result": {
              "type": "i32"
            }
          },
          {
            "limit": {
              "type": "u32"
            }
          },
          {
            "requested": {
              "type": "u64"
            }
          },
          {
            "allowed": {
              "type": "u64"
            }
          },
          {
            "diagnostic": {
              "type": {
                "kind": "text"
              }
            }
          }
        ]
      },
      "VulkanAuditAssociation": {
        "members": [
          {
            "device": {
              "type": "u32"
            }
          },
          {
            "platform_adapter": {
              "type": "u32"
            }
          },
          {
            "match": {
              "type": "u32"
            }
          },
          {
            "luid": {
              "type": {
                "element": "u8",
                "count": 8
              }
            }
          },
          {
            "node_mask": {
              "type": "u32"
            }
          }
        ]
      },
      "VulkanAuditDevice": {
        "members": [
          {
            "id": {
              "type": "u32"
            }
          },
          {
            "effective_api": {
              "type": "u32"
            }
          },
          {
            "baseline": {
              "type": "b8"
            }
          },
          {
            "properties": {
              "type": {
                "kind": "span",
                "element": "VulkanAuditPhysicalDeviceProperties"
              }
            }
          },
          {
            "features": {
              "type": {
                "kind": "span",
                "element": "VulkanAuditPhysicalDeviceFeatures"
              }
            }
          },
          {
            "identity_queried": {
              "type": "b8"
            }
          },
          {
            "identity": {
              "type": "VulkanAuditPhysicalDeviceIDProperties"
            }
          },
          {
            "drm_queried": {
              "type": "b8"
            }
          },
          {
            "drm": {
              "type": "VulkanAuditPhysicalDeviceDrmPropertiesEXT"
            }
          },
          {
            "pci_queried": {
              "type": "b8"
            }
          },
          {
            "pci": {
              "type": "VulkanAuditPhysicalDevicePCIBusInfoPropertiesEXT"
            }
          },
          {
            "driver_queried": {
              "type": "b8"
            }
          },
          {
            "driver": {
              "type")schema"
R"schema(: "VulkanAuditPhysicalDeviceDriverProperties"
            }
          },
          {
            "maintenance_queried": {
              "type": "b8"
            }
          },
          {
            "maintenance": {
              "type": "b8"
            }
          },
          {
            "khr_maintenance": {
              "type": "b8"
            }
          },
          {
            "ext_maintenance": {
              "type": "b8"
            }
          },
          {
            "swapchain": {
              "type": "b8"
            }
          },
          {
            "khr_dependencies": {
              "type": "b8"
            }
          },
          {
            "ext_dependencies": {
              "type": "b8"
            }
          },
          {
            "google_hlsl": {
              "type": "b8"
            }
          },
          {
            "google_user_type": {
              "type": "b8"
            }
          },
          {
            "non_semantic": {
              "type": "b8"
            }
          },
          {
            "spirv14": {
              "type": "b8"
            }
          },
          {
            "float_controls": {
              "type": "b8"
            }
          },
          {
            "queues": {
              "type": {
                "kind": "span",
                "element": "VulkanAuditQueueFamilyProperties"
              }
            }
          },
          {
            "memory_heaps": {
              "type": {
                "kind": "span",
                "element": "VulkanAuditMemoryHeap"
              }
            }
          },
          {
            "memory_types": {
              "type": {
                "kind": "span",
                "element": "VulkanAuditMemoryType"
              }
            }
          },
          {
            "extensions": {
              "type": {
                "kind": "span",
                "element": "VulkanAuditExtension"
              }
            }
          },
          {
            "formats": {
              "type": {
                "kind": "span",
                "element": "VulkanAuditFormat"
              }
            }
          }
        ]
      },
      "RenderingAuditHeader": {
        "members": [
          {
            "version": {
              "type": "u32"
            }
          },
          {
            "profile": {
              "type": "RenderingAuditProfile"
            }
          },
          {
            "owner": {
              "type": "u64"
            }
          },
          {
            "capture": {
              "type": "u64"
            }
          },
          {
            "begin_ns": {
              "type": "u64"
            }
          },
          {
            "end_ns": {
              "type": "u64"
            }
          },
          {
            "clock": {
              "type": "RenderingAuditClock"
            }
          },
          {
            "inventory_complete": {
              "type": "b8"
            }
          },
          {
            "platform_status": {
              "type": "VulkanAuditQueryStatus"
            }
          },
          {
            "platform_provider": {
              "type": "u64"
            }
          },
          {
            "platform_capture": {
              "type": "u64"
            }
          },
          {
            "platform_revision": {
              "type": "u64"
            }
          },
          {
            "platform_service_status": {
              "type": "u32"
            }
          },
          {
            "platform_last_update": {
              "type": "u32"
            }
          },
          {
            "platform_failure_stage": {
              "type": "u32"
            }
          },
          {
            "platform_failure_reason": {
              "type": "u32"
            }
          },
          {
            "platform_error_domain": {
              "type": "u32"
            }
          },
          {
            "platform_native_error": {
              "type": "u32"
            }
          },
          {
            "platform_in_progress": {
              "type": "b8"
            }
          },
          {
            "platform_completed_capture": {
              "type": "u64"
            }
          },
          {
            "loader_api": {
              "type": "u32"
            }
          },
          {
            "instance_api": {
              "type": "u32"
            }
          },
          {
            "application_ceiling": {
              "type": "u32"
            }
          },
          {
            "instance_profile": {
              "type": "u32"
            }
          },
          {
            "validation_mode": {
              "type": "u32"
            }
          },
          {
            "enabled_khr": {
              "type": "b8"
            }
          },
          {
            "enabled_ext": {
              "type": "b8"
            }
          },
          {
            "native_calls": {
              "type": "u32"
            }
          },
          {
            "bounds": {
              "type": "VulkanAuditBounds"
            }
          },
          {
            "library_name": {
              "type": {
                "kind": "text"
              }
            }
          },
          {
            "library_path": {
              "type": {
                "kind": "text"
              }
            }
          },
          {
            "bootstrap_calls": {
              "type": "u32"
            }
          },
          {
            "layer_attempts": {
              "type": "u32"
            }
          },
          {
            "global_attempts": {
              "type": "u32"
            }
          },
          {
            "validation_attempts": {
              "type": "u32"
            }
          },
          {
            "diagnostic_total": {
              "type": "u64"
            }
          },
          {
            "diagnostic_errors": {
              "type": "u64"
            }
          },
          {
            "diagnostic_truncated": {
              "type": "u64"
            }
          },
          {
            "diagnostic_dropped": {
              "type": "u64"
            }
          },
          {
            "diagnostic_invalid_text": {
              "type": "u64"
            }
          },
          {
            "diagnostic_pending": {
              "type": "u64"
            }
          },
          {
            "diagnostics": {
              "type": {
                "kind": "span",
                "element": "VulkanAuditDiagnostic"
              }
            }
          },
          {
            "devices": {
              "type": {
                "kind": "span",
                "element": "VulkanAuditDevice"
              }
            }
          },
          {
            "layers": {
              "type": {
                "kind": "span",
                "element": "VulkanAuditLayer"
              }
            }
          },
          {
            "extensions": {
              "type": {
                "kind": "span",
                "element": "VulkanAuditExtension"
              }
            }
          },
          {
            "queries": {
              "type": {
                "kind": "span",
                "element": "VulkanAuditQuery"
              }
            }
          },
          {
            "associations": {
              "type": {
                "kind": "span",
                "element": "VulkanAuditAssociation"
              }
            }
          }
        ]
      }
    }
  }
}
)schema"
