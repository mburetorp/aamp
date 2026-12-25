// ----------------------------------------------------------------
// File: gpu_opengl_translation.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <glad/gl.h>
#include <framework/graphics/gpu/gpu_types.h>

// ----------------------------------------------------------------
// Namespace:	FGpuTranslation_OpenGL
// Description:	Type conversion and state-application helpers for the OpenGL driver
// ----------------------------------------------------------------
namespace FGpuTranslation_OpenGL
{
	// ----------------------------------------------------------------
	// Function:	ToUsage
	// Description:	Convert FGpuUsage to OpenGL buffer usage hint
	// ----------------------------------------------------------------
	inline GLint ToUsage(FGpuUsage Usage)
	{
		switch (Usage)
		{
			case F_GPU_USAGE_STATIC:
				return GL_STATIC_DRAW;
			case F_GPU_USAGE_DYNAMIC:
				return GL_DYNAMIC_DRAW;

			default:
				F_ASSERT(false);
				return 0;
		}
	}

	// ----------------------------------------------------------------
	// Function:	ToBufferTarget
	// Description:	Select primary OpenGL buffer target from usage flags
	// ----------------------------------------------------------------
	inline GLint ToBufferTarget(uint32 Usage)
	{
		if (Usage & F_GPU_BUFFER_USAGE_INDEX)
			return GL_ELEMENT_ARRAY_BUFFER;
		if (Usage & F_GPU_BUFFER_USAGE_VERTEX)
			return GL_ARRAY_BUFFER;
		if (Usage & F_GPU_BUFFER_USAGE_CONSTANT)
			return GL_UNIFORM_BUFFER;
		if (Usage & F_GPU_BUFFER_USAGE_INDIRECT)
			return GL_DRAW_INDIRECT_BUFFER;
		if (Usage & (F_GPU_BUFFER_USAGE_STORAGE_READ | F_GPU_BUFFER_USAGE_STORAGE_WRITE))
			return GL_SHADER_STORAGE_BUFFER;
		F_ASSERT(false);
		return 0;
	}

	// ----------------------------------------------------------------
	// Function:	ToDataType
	// Description:	Convert FGpuDataType to OpenGL data type
	// ----------------------------------------------------------------
	inline GLint ToDataType(FGpuDataType DataType)
	{
		switch (DataType)
		{
			case F_GPU_DATATYPE_INT8:
				return GL_BYTE;
			case F_GPU_DATATYPE_INT16:
				return GL_SHORT;
			case F_GPU_DATATYPE_INT32:
				return GL_INT;
			case F_GPU_DATATYPE_UINT8:
				return GL_UNSIGNED_BYTE;
			case F_GPU_DATATYPE_UINT16:
				return GL_UNSIGNED_SHORT;
			case F_GPU_DATATYPE_UINT32:
				return GL_UNSIGNED_INT;
			case F_GPU_DATATYPE_FLOAT32:
				return GL_FLOAT;

			default:
				F_ASSERT(false);
				return 0;
		}
	}

	// ----------------------------------------------------------------
	// Function:	ToClearFlags
	// Description:	Convert FGpu clear flags to OpenGL clear mask bits
	// ----------------------------------------------------------------
	inline GLint ToClearFlags(int ClearFlags)
	{
		int glClearFlags = 0;

		if (ClearFlags & F_GPU_CLEAR_COLOR)
			glClearFlags |= GL_COLOR_BUFFER_BIT;
		if (ClearFlags & F_GPU_CLEAR_DEPTH)
			glClearFlags |= GL_DEPTH_BUFFER_BIT;
		if (ClearFlags & F_GPU_CLEAR_STENCIL)
			glClearFlags |= GL_STENCIL_BUFFER_BIT;

		return glClearFlags;
	}

	// ----------------------------------------------------------------
	// Function:	ToStencilOp
	// Description:	Convert FGpuStencilOperation to OpenGL stencil operation
	// ----------------------------------------------------------------
	inline GLint ToStencilOp(FGpuStencilOperation StencilOp)
	{
		switch (StencilOp)
		{
			case F_GPU_STENCILOP_ZERO:
				return GL_ZERO;
			case F_GPU_STENCILOP_KEEP:
				return GL_KEEP;
			case F_GPU_STENCILOP_REPLACE:
				return GL_REPLACE;
			case F_GPU_STENCILOP_INCR:
				return GL_INCR;
			case F_GPU_STENCILOP_DECR:
				return GL_DECR;
			case F_GPU_STENCILOP_INCR_WRAP:
				return GL_INCR_WRAP;
			case F_GPU_STENCILOP_DECR_WRAP:
				return GL_DECR_WRAP;
			case F_GPU_STENCILOP_INVERT:
				return GL_INVERT;

			default:
				F_ASSERT(false);
				return 0;
		}
	}

	// ----------------------------------------------------------------
	// Function:	ToStencilTest
	// Description:	Convert FGpuTest to OpenGL comparison function
	// ----------------------------------------------------------------
	inline GLint ToStencilTest(FGpuTest StencilTest)
	{
		switch (StencilTest)
		{
			case F_GPU_TEST_LESS:
				return GL_LESS;
			case F_GPU_TEST_LESS_EQUAL:
				return GL_LEQUAL;
			case F_GPU_TEST_EQUAL:
				return GL_EQUAL;
			case F_GPU_TEST_NOT_EQUAL:
				return GL_NOTEQUAL;
			case F_GPU_TEST_GREATER:
				return GL_GREATER;
			case F_GPU_TEST_GREATER_EQUAL:
				return GL_GEQUAL;
			case F_GPU_TEST_ALWAYS:
				return GL_ALWAYS;

			default:
				F_ASSERT(false);
				return 0;
		}
	}

	// ----------------------------------------------------------------
	// Function:	ToPrimitive
	// Description:	Convert FGpuPrimitive to OpenGL primitive type
	// ----------------------------------------------------------------
	inline GLint ToPrimitive(FGpuPrimitive Prim)
	{
		switch (Prim)
		{
			case F_GPU_PRIMITIVE_LINE_LIST:
				return GL_LINES;
			case F_GPU_PRIMITIVE_POINT_LIST:
				return GL_POINTS;
			case F_GPU_PRIMITIVE_TRIANGLE_LIST:
				return GL_TRIANGLES;
			case F_GPU_PRIMITIVE_TRIANGLE_STRIP:
				return GL_TRIANGLE_STRIP;

			default:
				F_ASSERT(false);
				return 0;
		}
	}

	// ----------------------------------------------------------------
	// Function:	ToTextureTarget
	// Description:	Convert FGpuTextureType to the corresponding OpenGL texture target
	// ----------------------------------------------------------------
	inline GLenum ToTextureTarget(FGpuTextureType Type)
	{
		switch (Type)
		{
			case F_GPU_TEXTURE_2D:
				return GL_TEXTURE_2D;
			case F_GPU_TEXTURE_2D_ARRAY:
				return GL_TEXTURE_2D_ARRAY;
			case F_GPU_TEXTURE_3D:
				return GL_TEXTURE_3D;
			case F_GPU_TEXTURE_CUBE:
				return GL_TEXTURE_CUBE_MAP;

			default:
				F_ASSERT(false);
				return GL_TEXTURE_2D;
		}
	}

	// ----------------------------------------------------------------
	// Function:	ToTextureInternalFormat
	// Description:	Convert FGpuTextureFormat to OpenGL internal format
	// ----------------------------------------------------------------
	inline GLint ToTextureInternalFormat(FGpuTextureFormat Fmt)
	{
		switch (Fmt)
		{
			case F_GPU_TEXTURE_FORMAT_R8:
				return GL_R8;
			case F_GPU_TEXTURE_FORMAT_RG8:
				return GL_RG8;
			case F_GPU_TEXTURE_FORMAT_RGBA8:
				return GL_RGBA8;
			case F_GPU_TEXTURE_FORMAT_R16:
				return GL_R16;
			case F_GPU_TEXTURE_FORMAT_RG16:
				return GL_RG16;
			case F_GPU_TEXTURE_FORMAT_RGBA16:
				return GL_RGBA16;
			case F_GPU_TEXTURE_FORMAT_RGB10_A2:
				return GL_RGB10_A2;
			case F_GPU_TEXTURE_FORMAT_SRGB8_A8:
				return GL_SRGB8_ALPHA8;
			case F_GPU_TEXTURE_FORMAT_R16F:
				return GL_R16F;
			case F_GPU_TEXTURE_FORMAT_RG16F:
				return GL_RG16F;
			case F_GPU_TEXTURE_FORMAT_RGBA16F:
				return GL_RGBA16F;
			case F_GPU_TEXTURE_FORMAT_R32F:
				return GL_R32F;
			case F_GPU_TEXTURE_FORMAT_RG32F:
				return GL_RG32F;
			case F_GPU_TEXTURE_FORMAT_RGBA32F:
				return GL_RGBA32F;
			case F_GPU_TEXTURE_FORMAT_R11F_G11F_B10F:
				return GL_R11F_G11F_B10F;
			case F_GPU_TEXTURE_FORMAT_R16UI:
				return GL_R16UI;
			case F_GPU_TEXTURE_FORMAT_R32UI:
				return GL_R32UI;
			case F_GPU_TEXTURE_FORMAT_RGBA8UI:
				return GL_RGBA8UI;
			case F_GPU_TEXTURE_FORMAT_RGBA16UI:
				return GL_RGBA16UI;
			case F_GPU_TEXTURE_FORMAT_RGBA32UI:
				return GL_RGBA32UI;
			case F_GPU_TEXTURE_FORMAT_R32I:
				return GL_R32I;
			case F_GPU_TEXTURE_FORMAT_RGBA32I:
				return GL_RGBA32I;
			case F_GPU_TEXTURE_FORMAT_Z16:
				return GL_DEPTH_COMPONENT16;
			case F_GPU_TEXTURE_FORMAT_Z24:
				return GL_DEPTH_COMPONENT24;
			case F_GPU_TEXTURE_FORMAT_Z32F:
				return GL_DEPTH_COMPONENT32F;
			case F_GPU_TEXTURE_FORMAT_Z24_S8:
				return GL_DEPTH24_STENCIL8;
			case F_GPU_TEXTURE_FORMAT_Z32F_S8:
				return GL_DEPTH32F_STENCIL8;

			default:
				F_ASSERT(false);
				return 0;
		}
	}

	// ----------------------------------------------------------------
	// Function:	ToTextureType
	// Description:	Return the OpenGL pixel data type for the given texture format
	// ----------------------------------------------------------------
	inline GLint ToTextureType(FGpuTextureFormat Fmt)
	{
		switch (Fmt)
		{
			case F_GPU_TEXTURE_FORMAT_R16:
			case F_GPU_TEXTURE_FORMAT_RG16:
			case F_GPU_TEXTURE_FORMAT_RGBA16:
			case F_GPU_TEXTURE_FORMAT_R16UI:
			case F_GPU_TEXTURE_FORMAT_RGBA16UI:
				return GL_UNSIGNED_SHORT;

			case F_GPU_TEXTURE_FORMAT_R16F:
			case F_GPU_TEXTURE_FORMAT_RG16F:
			case F_GPU_TEXTURE_FORMAT_RGBA16F:
			case F_GPU_TEXTURE_FORMAT_R32F:
			case F_GPU_TEXTURE_FORMAT_RG32F:
			case F_GPU_TEXTURE_FORMAT_RGBA32F:
				return GL_FLOAT;

			case F_GPU_TEXTURE_FORMAT_R11F_G11F_B10F:
				return GL_UNSIGNED_INT_10F_11F_11F_REV;

			case F_GPU_TEXTURE_FORMAT_R32UI:
			case F_GPU_TEXTURE_FORMAT_RGBA32UI:
				return GL_UNSIGNED_INT;

			case F_GPU_TEXTURE_FORMAT_R32I:
			case F_GPU_TEXTURE_FORMAT_RGBA32I:
				return GL_INT;

			case F_GPU_TEXTURE_FORMAT_Z24_S8:
				return GL_UNSIGNED_INT_24_8;

			case F_GPU_TEXTURE_FORMAT_Z32F_S8:
				return GL_FLOAT_32_UNSIGNED_INT_24_8_REV;

			default:
				return GL_UNSIGNED_BYTE;
		}
	}

	// ----------------------------------------------------------------
	// Function:	ToTextureBaseFormat
	// Description:	Return the OpenGL base format for the given texture format
	// ----------------------------------------------------------------
	inline GLint ToTextureBaseFormat(FGpuTextureFormat Fmt)
	{
		switch (Fmt)
		{
			case F_GPU_TEXTURE_FORMAT_R8:
			case F_GPU_TEXTURE_FORMAT_R16:
			case F_GPU_TEXTURE_FORMAT_R16F:
			case F_GPU_TEXTURE_FORMAT_R32F:
				return GL_RED;

			case F_GPU_TEXTURE_FORMAT_R16UI:
			case F_GPU_TEXTURE_FORMAT_R32UI:
			case F_GPU_TEXTURE_FORMAT_R32I:
				return GL_RED_INTEGER;

			case F_GPU_TEXTURE_FORMAT_RG8:
			case F_GPU_TEXTURE_FORMAT_RG16:
			case F_GPU_TEXTURE_FORMAT_RG16F:
			case F_GPU_TEXTURE_FORMAT_RG32F:
				return GL_RG;

			case F_GPU_TEXTURE_FORMAT_R11F_G11F_B10F:
				return GL_RGB;

			case F_GPU_TEXTURE_FORMAT_RGBA8:
			case F_GPU_TEXTURE_FORMAT_RGBA16:
			case F_GPU_TEXTURE_FORMAT_RGB10_A2:
			case F_GPU_TEXTURE_FORMAT_SRGB8_A8:
			case F_GPU_TEXTURE_FORMAT_RGBA16F:
			case F_GPU_TEXTURE_FORMAT_RGBA32F:
				return GL_RGBA;

			case F_GPU_TEXTURE_FORMAT_RGBA8UI:
			case F_GPU_TEXTURE_FORMAT_RGBA16UI:
			case F_GPU_TEXTURE_FORMAT_RGBA32UI:
			case F_GPU_TEXTURE_FORMAT_RGBA32I:
				return GL_RGBA_INTEGER;

			case F_GPU_TEXTURE_FORMAT_Z16:
			case F_GPU_TEXTURE_FORMAT_Z24:
			case F_GPU_TEXTURE_FORMAT_Z32F:
				return GL_DEPTH_COMPONENT;

			case F_GPU_TEXTURE_FORMAT_Z24_S8:
			case F_GPU_TEXTURE_FORMAT_Z32F_S8:
				return GL_DEPTH_STENCIL;
		}

		F_ASSERT(false);
		return 0;
	}

	// ----------------------------------------------------------------
	// Function:	ToTextureClamp
	// Description:	Convert FGpuTextureWrap to OpenGL wrap mode
	// ----------------------------------------------------------------
	inline GLint ToTextureClamp(FGpuTextureWrap TexClamp)
	{
		switch (TexClamp)
		{
			case F_GPU_TEXTURE_WRAP_REPEAT:
				return GL_REPEAT;
			case F_GPU_TEXTURE_WRAP_CLAMP:
				return GL_CLAMP_TO_EDGE;

			default:
				F_ASSERT(false);
				return 0;
		}
	}

	// ----------------------------------------------------------------
	// Function:	ApplyZTest
	// Description:	Set the OpenGL depth test function
	// ----------------------------------------------------------------
	inline void ApplyZTest(int ZTest)
	{
		switch (ZTest)
		{
			case F_GPU_TEST_LESS:
				glDepthFunc(GL_LESS);
				break;
			case F_GPU_TEST_LESS_EQUAL:
				glDepthFunc(GL_LEQUAL);
				break;
			case F_GPU_TEST_EQUAL:
				glDepthFunc(GL_EQUAL);
				break;
			case F_GPU_TEST_NOT_EQUAL:
				glDepthFunc(GL_NOTEQUAL);
				break;
			case F_GPU_TEST_GREATER:
				glDepthFunc(GL_GREATER);
				break;
			case F_GPU_TEST_GREATER_EQUAL:
				glDepthFunc(GL_GEQUAL);
				break;
			case F_GPU_TEST_ALWAYS:
				glDepthFunc(GL_ALWAYS);
				break;

			default:
				F_ASSERT(false);
		}
	}

	// ----------------------------------------------------------------
	// Function:	ApplyCullMode
	// Description:	Set the OpenGL face cull mode
	// ----------------------------------------------------------------
	inline void ApplyCullMode(int CullMode)
	{
		switch (CullMode)
		{
			case F_GPU_CULL_NONE:
				glDisable(GL_CULL_FACE);
				break;
			case F_GPU_CULL_BACK:
				glEnable(GL_CULL_FACE);
				glCullFace(GL_BACK);
				break;
			case F_GPU_CULL_FRONT:
				glEnable(GL_CULL_FACE);
				glCullFace(GL_FRONT);
				break;

			default:
				F_ASSERT(false);
		}
	}

	// ----------------------------------------------------------------
	// Function:	ApplyBlendMode
	// Description:	Set the OpenGL blend mode
	// ----------------------------------------------------------------
	inline void ApplyBlendMode(int BlendMode)
	{
		switch (BlendMode)
		{
			case F_GPU_BLENDMODE_REPLACE:
				glDisable(GL_BLEND);
				break;
			case F_GPU_BLENDMODE_ADD:
				glEnable(GL_BLEND);
				glBlendFunc(GL_ONE, GL_ONE);
				break;
			case F_GPU_BLENDMODE_SCREEN:
				glEnable(GL_BLEND);
				glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_COLOR);
				break;
			case F_GPU_BLENDMODE_MODULATE:
				glEnable(GL_BLEND);
				glBlendFunc(GL_ZERO, GL_SRC_COLOR);
				break;
			case F_GPU_BLENDMODE_ALPHAADD:
				glEnable(GL_BLEND);
				glBlendFunc(GL_SRC_ALPHA, GL_ONE);
				break;
			case F_GPU_BLENDMODE_ALPHABLEND:
				glEnable(GL_BLEND);
				glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
				break;
			case F_GPU_BLENDMODE_ALPHABLEND_PREMULT:
				glEnable(GL_BLEND);
				glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
				break;

			default:
				F_ASSERT(false);
		}
	}

	// ----------------------------------------------------------------
	// Function:	ApplyRasterMode
	// Description:	Set the OpenGL polygon fill/wire mode
	// ----------------------------------------------------------------
	inline void ApplyRasterMode(int RasterMode)
	{
		switch (RasterMode)
		{
			case F_GPU_RASTERMODE_WIRE:
				glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
				break;
			case F_GPU_RASTERMODE_FILL:
				glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
				break;

			default:
				F_ASSERT(false);
		}
	}
}
