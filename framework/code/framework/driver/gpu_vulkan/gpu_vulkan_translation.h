// ----------------------------------------------------------------
// File: gpu_vulkan_translation.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <vulkan/vulkan.h>
#include <framework/graphics/gpu/gpu_types.h>

// ----------------------------------------------------------------
// Namespace:	FGpuTranslation_Vulkan
// Description:	Type conversion helpers for the Vulkan GPU driver
// ----------------------------------------------------------------
namespace FGpuTranslation_Vulkan
{
	// ----------------------------------------------------------------
	// Function:	ToFormat
	// Description:	Convert FGpuTextureFormat to VkFormat
	// ----------------------------------------------------------------
	inline VkFormat ToFormat(FGpuTextureFormat Format)
	{
		switch (Format)
		{
			case F_GPU_TEXTURE_FORMAT_R8:
				return VK_FORMAT_R8_UNORM;
			case F_GPU_TEXTURE_FORMAT_RG8:
				return VK_FORMAT_R8G8_UNORM;
			case F_GPU_TEXTURE_FORMAT_RGBA8:
				return VK_FORMAT_R8G8B8A8_UNORM;
			case F_GPU_TEXTURE_FORMAT_R16:
				return VK_FORMAT_R16_UNORM;
			case F_GPU_TEXTURE_FORMAT_RG16:
				return VK_FORMAT_R16G16_UNORM;
			case F_GPU_TEXTURE_FORMAT_RGBA16:
				return VK_FORMAT_R16G16B16A16_UNORM;
			case F_GPU_TEXTURE_FORMAT_RGB10_A2:
				return VK_FORMAT_A2B10G10R10_UNORM_PACK32;
			case F_GPU_TEXTURE_FORMAT_SRGB8_A8:
				return VK_FORMAT_R8G8B8A8_SRGB;
			case F_GPU_TEXTURE_FORMAT_R16F:
				return VK_FORMAT_R16_SFLOAT;
			case F_GPU_TEXTURE_FORMAT_RG16F:
				return VK_FORMAT_R16G16_SFLOAT;
			case F_GPU_TEXTURE_FORMAT_RGBA16F:
				return VK_FORMAT_R16G16B16A16_SFLOAT;
			case F_GPU_TEXTURE_FORMAT_R32F:
				return VK_FORMAT_R32_SFLOAT;
			case F_GPU_TEXTURE_FORMAT_RG32F:
				return VK_FORMAT_R32G32_SFLOAT;
			case F_GPU_TEXTURE_FORMAT_RGBA32F:
				return VK_FORMAT_R32G32B32A32_SFLOAT;
			case F_GPU_TEXTURE_FORMAT_R11F_G11F_B10F:
				return VK_FORMAT_B10G11R11_UFLOAT_PACK32;
			case F_GPU_TEXTURE_FORMAT_R16UI:
				return VK_FORMAT_R16_UINT;
			case F_GPU_TEXTURE_FORMAT_R32UI:
				return VK_FORMAT_R32_UINT;
			case F_GPU_TEXTURE_FORMAT_RGBA8UI:
				return VK_FORMAT_R8G8B8A8_UINT;
			case F_GPU_TEXTURE_FORMAT_RGBA16UI:
				return VK_FORMAT_R16G16B16A16_UINT;
			case F_GPU_TEXTURE_FORMAT_RGBA32UI:
				return VK_FORMAT_R32G32B32A32_UINT;
			case F_GPU_TEXTURE_FORMAT_R32I:
				return VK_FORMAT_R32_SINT;
			case F_GPU_TEXTURE_FORMAT_RGBA32I:
				return VK_FORMAT_R32G32B32A32_SINT;
			case F_GPU_TEXTURE_FORMAT_Z16:
				return VK_FORMAT_D16_UNORM;
			case F_GPU_TEXTURE_FORMAT_Z24:
				return VK_FORMAT_X8_D24_UNORM_PACK32;
			case F_GPU_TEXTURE_FORMAT_Z32F:
				return VK_FORMAT_D32_SFLOAT;
			case F_GPU_TEXTURE_FORMAT_Z24_S8:
				return VK_FORMAT_D24_UNORM_S8_UINT;
			case F_GPU_TEXTURE_FORMAT_Z32F_S8:
				return VK_FORMAT_D32_SFLOAT_S8_UINT;
			default:
				F_ASSERT_MSG(false, "Unsupported texture format");
				return VK_FORMAT_UNDEFINED;
		}
	}

	// ----------------------------------------------------------------
	// Function:	ToVertexFormat
	// Description:	Convert (FGpuDataType, nComponents, bNormalize) to VkFormat
	// ----------------------------------------------------------------
	inline VkFormat ToVertexFormat(FGpuDataType DataType, uint32 nComponents, bool bNormalize)
	{
		switch (DataType)
		{
			case F_GPU_DATATYPE_FLOAT32:
				switch (nComponents)
				{
					case 1: return VK_FORMAT_R32_SFLOAT;
					case 2: return VK_FORMAT_R32G32_SFLOAT;
					case 3: return VK_FORMAT_R32G32B32_SFLOAT;
					case 4: return VK_FORMAT_R32G32B32A32_SFLOAT;
					default: break;
				}
				break;
			case F_GPU_DATATYPE_INT8:
				switch (nComponents)
				{
					case 2: return bNormalize ? VK_FORMAT_R8G8_SNORM : VK_FORMAT_R8G8_SINT;
					case 4: return bNormalize ? VK_FORMAT_R8G8B8A8_SNORM : VK_FORMAT_R8G8B8A8_SINT;
					default: break;
				}
				break;
			case F_GPU_DATATYPE_UINT8:
				switch (nComponents)
				{
					case 2: return bNormalize ? VK_FORMAT_R8G8_UNORM : VK_FORMAT_R8G8_UINT;
					case 4: return bNormalize ? VK_FORMAT_R8G8B8A8_UNORM : VK_FORMAT_R8G8B8A8_UINT;
					default: break;
				}
				break;
			case F_GPU_DATATYPE_INT16:
				switch (nComponents)
				{
					case 2: return bNormalize ? VK_FORMAT_R16G16_SNORM : VK_FORMAT_R16G16_SINT;
					case 4: return bNormalize ? VK_FORMAT_R16G16B16A16_SNORM : VK_FORMAT_R16G16B16A16_SINT;
					default: break;
				}
				break;
			case F_GPU_DATATYPE_INT32:
				switch (nComponents)
				{
					case 1: return VK_FORMAT_R32_SINT;
					case 2: return VK_FORMAT_R32G32_SINT;
					case 3: return VK_FORMAT_R32G32B32_SINT;
					case 4: return VK_FORMAT_R32G32B32A32_SINT;
					default: break;
				}
				break;
			case F_GPU_DATATYPE_UINT16:
				switch (nComponents)
				{
					case 2: return bNormalize ? VK_FORMAT_R16G16_UNORM : VK_FORMAT_R16G16_UINT;
					case 4: return bNormalize ? VK_FORMAT_R16G16B16A16_UNORM : VK_FORMAT_R16G16B16A16_UINT;
					default: break;
				}
				break;
			case F_GPU_DATATYPE_UINT32:
				switch (nComponents)
				{
					case 1: return VK_FORMAT_R32_UINT;
					case 2: return VK_FORMAT_R32G32_UINT;
					case 3: return VK_FORMAT_R32G32B32_UINT;
					case 4: return VK_FORMAT_R32G32B32A32_UINT;
					default: break;
				}
				break;
			default:
				break;
		}

		F_ASSERT_MSG(false, "Unsupported vertex element format");
		return VK_FORMAT_R32_SFLOAT;
	}

	// ----------------------------------------------------------------
	// Function:	ToCompareOp
	// Description:	Convert a packed FGpuTest value to VkCompareOp
	// ----------------------------------------------------------------
	inline VkCompareOp ToCompareOp(uint32 Test)
	{
		switch (FGpuTest(Test))
		{
			case F_GPU_TEST_LESS:
				return VK_COMPARE_OP_LESS;
			case F_GPU_TEST_LESS_EQUAL:
				return VK_COMPARE_OP_LESS_OR_EQUAL;
			case F_GPU_TEST_EQUAL:
				return VK_COMPARE_OP_EQUAL;
			case F_GPU_TEST_NOT_EQUAL:
				return VK_COMPARE_OP_NOT_EQUAL;
			case F_GPU_TEST_GREATER:
				return VK_COMPARE_OP_GREATER;
			case F_GPU_TEST_GREATER_EQUAL:
				return VK_COMPARE_OP_GREATER_OR_EQUAL;
			case F_GPU_TEST_ALWAYS:
				return VK_COMPARE_OP_ALWAYS;
			default:
				F_ASSERT(false);
				return VK_COMPARE_OP_ALWAYS;
		}
	}

	// ----------------------------------------------------------------
	// Function:	ToStencilOp
	// Description:	Convert a packed FGpuStencilOperation value to VkStencilOp
	// ----------------------------------------------------------------
	inline VkStencilOp ToStencilOp(uint32 Op)
	{
		switch (FGpuStencilOperation(Op))
		{
			case F_GPU_STENCILOP_ZERO:
				return VK_STENCIL_OP_ZERO;
			case F_GPU_STENCILOP_KEEP:
				return VK_STENCIL_OP_KEEP;
			case F_GPU_STENCILOP_REPLACE:
				return VK_STENCIL_OP_REPLACE;
			case F_GPU_STENCILOP_INCR:
				return VK_STENCIL_OP_INCREMENT_AND_CLAMP;
			case F_GPU_STENCILOP_DECR:
				return VK_STENCIL_OP_DECREMENT_AND_CLAMP;
			case F_GPU_STENCILOP_INCR_WRAP:
				return VK_STENCIL_OP_INCREMENT_AND_WRAP;
			case F_GPU_STENCILOP_DECR_WRAP:
				return VK_STENCIL_OP_DECREMENT_AND_WRAP;
			case F_GPU_STENCILOP_INVERT:
				return VK_STENCIL_OP_INVERT;
			default:
				F_ASSERT(false);
				return VK_STENCIL_OP_KEEP;
		}
	}

	// ----------------------------------------------------------------
	// Function:	ToPrimitive
	// Description:	Convert FGpuPrimitive to VkPrimitiveTopology
	// ----------------------------------------------------------------
	inline VkPrimitiveTopology ToPrimitive(FGpuPrimitive Primitive)
	{
		switch (Primitive)
		{
			case F_GPU_PRIMITIVE_TRIANGLE_LIST:
				return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
			case F_GPU_PRIMITIVE_TRIANGLE_STRIP:
				return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
			case F_GPU_PRIMITIVE_LINE_LIST:
				return VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
			case F_GPU_PRIMITIVE_POINT_LIST:
				return VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
			default:
				F_ASSERT(false);
				return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
		}
	}

	// ----------------------------------------------------------------
	// Function:	ToImageViewType
	// Description:	Convert FGpuTextureType to VkImageViewType
	// ----------------------------------------------------------------
	inline VkImageViewType ToImageViewType(FGpuTextureType Type)
	{
		switch (Type)
		{
			case F_GPU_TEXTURE_2D:
				return VK_IMAGE_VIEW_TYPE_2D;
			case F_GPU_TEXTURE_2D_ARRAY:
				return VK_IMAGE_VIEW_TYPE_2D_ARRAY;
			case F_GPU_TEXTURE_3D:
				return VK_IMAGE_VIEW_TYPE_3D;
			case F_GPU_TEXTURE_CUBE:
				return VK_IMAGE_VIEW_TYPE_CUBE;
			default:
				F_ASSERT(false);
				return VK_IMAGE_VIEW_TYPE_2D;
		}
	}

	// ----------------------------------------------------------------
	// Function:	ToBlendFactor
	// Description:	Fill a VkPipelineColorBlendAttachmentState from FGpuBlendMode
	// ----------------------------------------------------------------
	inline VkPipelineColorBlendAttachmentState ToBlendState(FGpuBlendMode Mode)
	{
		VkPipelineColorBlendAttachmentState Blend{};
		Blend.colorBlendOp = VK_BLEND_OP_ADD;
		Blend.alphaBlendOp = VK_BLEND_OP_ADD;
		Blend.blendEnable = Mode != F_GPU_BLENDMODE_REPLACE ? VK_TRUE : VK_FALSE;

		switch (Mode)
		{
			case F_GPU_BLENDMODE_REPLACE:
				Blend.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
				Blend.dstColorBlendFactor = VK_BLEND_FACTOR_ZERO;
				Blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
				Blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
				break;
			case F_GPU_BLENDMODE_ADD:
				Blend.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
				Blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
				Blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
				Blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
				break;
			case F_GPU_BLENDMODE_SCREEN:
				Blend.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
				Blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
				Blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
				Blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
				break;
			case F_GPU_BLENDMODE_MODULATE:
				Blend.srcColorBlendFactor = VK_BLEND_FACTOR_DST_COLOR;
				Blend.dstColorBlendFactor = VK_BLEND_FACTOR_ZERO;
				Blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_DST_COLOR;
				Blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
				break;
			case F_GPU_BLENDMODE_ALPHAADD:
				Blend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
				Blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
				Blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
				Blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
				break;
			case F_GPU_BLENDMODE_ALPHABLEND:
				Blend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
				Blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
				Blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
				Blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
				break;
			case F_GPU_BLENDMODE_ALPHABLEND_PREMULT:
				Blend.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
				Blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
				Blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
				Blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
				break;
			default:
				F_ASSERT(false);
				break;
		}

		return Blend;
	}
}
