// ----------------------------------------------------------------
// File: gpu_sdl_translation.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <SDL3/SDL.h>
#include <framework/graphics/gpu/gpu_types.h>

// ----------------------------------------------------------------
// Namespace:	FGpuTranslation_SDL
// Description:	Type conversion helpers for the SDL GPU driver
// ----------------------------------------------------------------
namespace FGpuTranslation_SDL
{
	// ----------------------------------------------------------------
	// Function:	ToTextureInternalFormat
	// Description:	Convert FGpuTextureFormat to SDL_GPUTextureFormat
	// ----------------------------------------------------------------
	inline SDL_GPUTextureFormat ToTextureInternalFormat(FGpuTextureFormat Fmt)
	{
		switch (Fmt)
		{
			case F_GPU_TEXTURE_FORMAT_R8:
				return SDL_GPU_TEXTUREFORMAT_R8_UNORM;
			case F_GPU_TEXTURE_FORMAT_RG8:
				return SDL_GPU_TEXTUREFORMAT_R8G8_UNORM;
			case F_GPU_TEXTURE_FORMAT_RGBA8:
				return SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
			case F_GPU_TEXTURE_FORMAT_R16:
				return SDL_GPU_TEXTUREFORMAT_R16_UNORM;
			case F_GPU_TEXTURE_FORMAT_RG16:
				return SDL_GPU_TEXTUREFORMAT_R16G16_UNORM;
			case F_GPU_TEXTURE_FORMAT_RGBA16:
				return SDL_GPU_TEXTUREFORMAT_R16G16B16A16_UNORM;
			case F_GPU_TEXTURE_FORMAT_RGB10_A2:
				return SDL_GPU_TEXTUREFORMAT_R10G10B10A2_UNORM;
			case F_GPU_TEXTURE_FORMAT_SRGB8_A8:
				return SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB;
			case F_GPU_TEXTURE_FORMAT_R16F:
				return SDL_GPU_TEXTUREFORMAT_R16_FLOAT;
			case F_GPU_TEXTURE_FORMAT_RG16F:
				return SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT;
			case F_GPU_TEXTURE_FORMAT_RGBA16F:
				return SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
			case F_GPU_TEXTURE_FORMAT_R32F:
				return SDL_GPU_TEXTUREFORMAT_R32_FLOAT;
			case F_GPU_TEXTURE_FORMAT_RG32F:
				return SDL_GPU_TEXTUREFORMAT_R32G32_FLOAT;
			case F_GPU_TEXTURE_FORMAT_RGBA32F:
				return SDL_GPU_TEXTUREFORMAT_R32G32B32A32_FLOAT;
			case F_GPU_TEXTURE_FORMAT_R11F_G11F_B10F:
				return SDL_GPU_TEXTUREFORMAT_R11G11B10_UFLOAT;
			case F_GPU_TEXTURE_FORMAT_R16UI:
				return SDL_GPU_TEXTUREFORMAT_R16_UINT;
			case F_GPU_TEXTURE_FORMAT_R32UI:
				return SDL_GPU_TEXTUREFORMAT_R32_UINT;
			case F_GPU_TEXTURE_FORMAT_RGBA8UI:
				return SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UINT;
			case F_GPU_TEXTURE_FORMAT_RGBA16UI:
				return SDL_GPU_TEXTUREFORMAT_R16G16B16A16_UINT;
			case F_GPU_TEXTURE_FORMAT_RGBA32UI:
				return SDL_GPU_TEXTUREFORMAT_R32G32B32A32_UINT;
			case F_GPU_TEXTURE_FORMAT_R32I:
				return SDL_GPU_TEXTUREFORMAT_R32_INT;
			case F_GPU_TEXTURE_FORMAT_RGBA32I:
				return SDL_GPU_TEXTUREFORMAT_R32G32B32A32_INT;
			case F_GPU_TEXTURE_FORMAT_Z16:
				return SDL_GPU_TEXTUREFORMAT_D16_UNORM;
			case F_GPU_TEXTURE_FORMAT_Z24:
				return SDL_GPU_TEXTUREFORMAT_D24_UNORM;
			case F_GPU_TEXTURE_FORMAT_Z32F:
				return SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
			case F_GPU_TEXTURE_FORMAT_Z24_S8:
				return SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT;
			case F_GPU_TEXTURE_FORMAT_Z32F_S8:
				return SDL_GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT;
			default:
				F_ASSERT_MSG(false, "Unsupported texture format");
				return SDL_GPU_TEXTUREFORMAT_INVALID;
		}
	}

	// ----------------------------------------------------------------
	// Function:	ToTextureType
	// Description:	Convert FGpuTextureType to SDL_GPUTextureType
	// ----------------------------------------------------------------
	inline SDL_GPUTextureType ToTextureType(FGpuTextureType Type)
	{
		switch (Type)
		{
			case F_GPU_TEXTURE_2D:
				return SDL_GPU_TEXTURETYPE_2D;
			case F_GPU_TEXTURE_2D_ARRAY:
				return SDL_GPU_TEXTURETYPE_2D_ARRAY;
			case F_GPU_TEXTURE_3D:
				return SDL_GPU_TEXTURETYPE_3D;
			case F_GPU_TEXTURE_CUBE:
				return SDL_GPU_TEXTURETYPE_CUBE;

			default:
				F_ASSERT(false);
				return SDL_GPU_TEXTURETYPE_2D;
		}
	}

	// ----------------------------------------------------------------
	// Function:	ToSamplerAddressMode
	// Description:	Convert FGpuTextureWrap to SDL_GPUSamplerAddressMode
	// ----------------------------------------------------------------
	inline SDL_GPUSamplerAddressMode ToSamplerAddressMode(FGpuTextureWrap Wrap)
	{
		return Wrap == F_GPU_TEXTURE_WRAP_CLAMP ? SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE : SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
	}

	// ----------------------------------------------------------------
	// Function:	ToCompareOp
	// Description:	Convert a packed FGpuTest value to SDL_GPUCompareOp
	// ----------------------------------------------------------------
	inline SDL_GPUCompareOp ToCompareOp(uint32 Test)
	{
		switch (FGpuTest(Test))
		{
			case F_GPU_TEST_LESS:
				return SDL_GPU_COMPAREOP_LESS;
			case F_GPU_TEST_LESS_EQUAL:
				return SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
			case F_GPU_TEST_EQUAL:
				return SDL_GPU_COMPAREOP_EQUAL;
			case F_GPU_TEST_NOT_EQUAL:
				return SDL_GPU_COMPAREOP_NOT_EQUAL;
			case F_GPU_TEST_GREATER:
				return SDL_GPU_COMPAREOP_GREATER;
			case F_GPU_TEST_GREATER_EQUAL:
				return SDL_GPU_COMPAREOP_GREATER_OR_EQUAL;
			case F_GPU_TEST_ALWAYS:
				return SDL_GPU_COMPAREOP_ALWAYS;

			default:
				F_ASSERT(false);
				return SDL_GPU_COMPAREOP_ALWAYS;
		}
	}

	// ----------------------------------------------------------------
	// Function:	ToStencilOp
	// Description:	Convert a packed FGpuStencilOperation value to SDL_GPUStencilOp
	// ----------------------------------------------------------------
	inline SDL_GPUStencilOp ToStencilOp(uint32 Op)
	{
		switch (FGpuStencilOperation(Op))
		{
			case F_GPU_STENCILOP_ZERO:
				return SDL_GPU_STENCILOP_ZERO;
			case F_GPU_STENCILOP_KEEP:
				return SDL_GPU_STENCILOP_KEEP;
			case F_GPU_STENCILOP_REPLACE:
				return SDL_GPU_STENCILOP_REPLACE;
			case F_GPU_STENCILOP_INCR:
				return SDL_GPU_STENCILOP_INCREMENT_AND_CLAMP;
			case F_GPU_STENCILOP_DECR:
				return SDL_GPU_STENCILOP_DECREMENT_AND_CLAMP;
			case F_GPU_STENCILOP_INCR_WRAP:
				return SDL_GPU_STENCILOP_INCREMENT_AND_WRAP;
			case F_GPU_STENCILOP_DECR_WRAP:
				return SDL_GPU_STENCILOP_DECREMENT_AND_WRAP;
			case F_GPU_STENCILOP_INVERT:
				return SDL_GPU_STENCILOP_INVERT;

			default:
				F_ASSERT(false);
				return SDL_GPU_STENCILOP_KEEP;
		}
	}

	// ----------------------------------------------------------------
	// Function:	ToPrimitive
	// Description:	Convert FGpuPrimitive to SDL_GPUPrimitiveType
	// ----------------------------------------------------------------
	inline SDL_GPUPrimitiveType ToPrimitive(FGpuPrimitive Primitive)
	{
		switch (Primitive)
		{
			case F_GPU_PRIMITIVE_TRIANGLE_LIST:
				return SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
			case F_GPU_PRIMITIVE_TRIANGLE_STRIP:
				return SDL_GPU_PRIMITIVETYPE_TRIANGLESTRIP;
			case F_GPU_PRIMITIVE_LINE_LIST:
				return SDL_GPU_PRIMITIVETYPE_LINELIST;
			case F_GPU_PRIMITIVE_POINT_LIST:
				return SDL_GPU_PRIMITIVETYPE_POINTLIST;

			default:
				F_ASSERT(false);
				return SDL_GPU_PRIMITIVETYPE_POINTLIST;
		}
	}

	// ----------------------------------------------------------------
	// Function:	ToVertexElementFormat
	// Description:	Convert a (FGpuDataType, nComponents, bNormalize) tuple to SDL_GPUVertexElementFormat
	// ----------------------------------------------------------------
	inline SDL_GPUVertexElementFormat ToVertexElementFormat(FGpuDataType DataType, uint32 nComponents, bool bNormalize)
	{
		switch (DataType)
		{
			case F_GPU_DATATYPE_FLOAT32:
				switch (nComponents)
				{
					case 1: return SDL_GPU_VERTEXELEMENTFORMAT_FLOAT;
					case 2: return SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
					case 3: return SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
					case 4: return SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;
					default: break;
				}
				break;
			case F_GPU_DATATYPE_INT8:
				switch (nComponents)
				{
					case 2: return bNormalize ? SDL_GPU_VERTEXELEMENTFORMAT_BYTE2_NORM : SDL_GPU_VERTEXELEMENTFORMAT_BYTE2;
					case 4: return bNormalize ? SDL_GPU_VERTEXELEMENTFORMAT_BYTE4_NORM : SDL_GPU_VERTEXELEMENTFORMAT_BYTE4;
					default: break;
				}
				break;
			case F_GPU_DATATYPE_UINT8:
				switch (nComponents)
				{
					case 2: return bNormalize ? SDL_GPU_VERTEXELEMENTFORMAT_UBYTE2_NORM : SDL_GPU_VERTEXELEMENTFORMAT_UBYTE2;
					case 4: return bNormalize ? SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM : SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4;
					default: break;
				}
				break;
			case F_GPU_DATATYPE_INT16:
				switch (nComponents)
				{
					case 2: return bNormalize ? SDL_GPU_VERTEXELEMENTFORMAT_SHORT2_NORM : SDL_GPU_VERTEXELEMENTFORMAT_SHORT2;
					case 4: return bNormalize ? SDL_GPU_VERTEXELEMENTFORMAT_SHORT4_NORM : SDL_GPU_VERTEXELEMENTFORMAT_SHORT4;
					default: break;
				}
				break;
			case F_GPU_DATATYPE_INT32:
				switch (nComponents)
				{
					case 1: return SDL_GPU_VERTEXELEMENTFORMAT_INT;
					case 2: return SDL_GPU_VERTEXELEMENTFORMAT_INT2;
					case 3: return SDL_GPU_VERTEXELEMENTFORMAT_INT3;
					case 4: return SDL_GPU_VERTEXELEMENTFORMAT_INT4;
					default: break;
				}
				break;
			case F_GPU_DATATYPE_UINT16:
				switch (nComponents)
				{
					case 2: return bNormalize ? SDL_GPU_VERTEXELEMENTFORMAT_USHORT2_NORM : SDL_GPU_VERTEXELEMENTFORMAT_USHORT2;
					case 4: return bNormalize ? SDL_GPU_VERTEXELEMENTFORMAT_USHORT4_NORM : SDL_GPU_VERTEXELEMENTFORMAT_USHORT4;
					default: break;
				}
				break;
			case F_GPU_DATATYPE_UINT32:
				switch (nComponents)
				{
					case 1: return SDL_GPU_VERTEXELEMENTFORMAT_UINT;
					case 2: return SDL_GPU_VERTEXELEMENTFORMAT_UINT2;
					case 3: return SDL_GPU_VERTEXELEMENTFORMAT_UINT3;
					case 4: return SDL_GPU_VERTEXELEMENTFORMAT_UINT4;
					default: break;
				}
				break;
			default:
				break;
		}

		F_ASSERT_MSG(false, "Unsupported vertex element format");
		return SDL_GPU_VERTEXELEMENTFORMAT_FLOAT;
	}

	// ----------------------------------------------------------------
	// Function:	ToBlendMode
	// Description:	Convert FGpuBlendMode to SDL_GPUColorTargetBlendState
	// ----------------------------------------------------------------
	inline SDL_GPUColorTargetBlendState ToBlendMode(FGpuBlendMode Mode)
	{
		SDL_GPUColorTargetBlendState Blend{};
		Blend.enable_blend = Mode != F_GPU_BLENDMODE_REPLACE;
		Blend.color_blend_op = SDL_GPU_BLENDOP_ADD;
		Blend.alpha_blend_op = SDL_GPU_BLENDOP_ADD;

		switch (Mode)
		{
			case F_GPU_BLENDMODE_REPLACE:
				Blend.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
				Blend.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
				Blend.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
				Blend.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
				break;
			case F_GPU_BLENDMODE_ADD:
				Blend.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
				Blend.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
				Blend.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
				Blend.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
				break;
			case F_GPU_BLENDMODE_SCREEN:
				Blend.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
				Blend.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_COLOR;
				Blend.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
				Blend.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_COLOR;
				break;
			case F_GPU_BLENDMODE_MODULATE:
				Blend.src_color_blendfactor = SDL_GPU_BLENDFACTOR_DST_COLOR;
				Blend.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
				Blend.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_DST_COLOR;
				Blend.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
				break;
			case F_GPU_BLENDMODE_ALPHAADD:
				Blend.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
				Blend.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
				Blend.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
				Blend.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
				break;
			case F_GPU_BLENDMODE_ALPHABLEND:
				Blend.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
				Blend.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
				Blend.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
				Blend.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
				break;
			case F_GPU_BLENDMODE_ALPHABLEND_PREMULT:
				Blend.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
				Blend.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
				Blend.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
				Blend.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
				break;
			default:
				F_ASSERT(false);
				break;
		}

		return Blend;
	}
}
