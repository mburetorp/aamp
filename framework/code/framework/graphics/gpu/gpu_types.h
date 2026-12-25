// ----------------------------------------------------------------
// File: gpu_types.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/base/base.h>
#include <framework/base/math/vec2.h>

inline constexpr int F_GPU_MAX_TEXTURE_BINDINGS		= 8;						// Maximum number of textures in a attrib struct
inline constexpr int F_GPU_MAX_ARRAY_LAYERS			= 16;						// Maximum number of layers in a 2D texture array
inline constexpr int F_GPU_MAX_CONSTANT_BINDINGS	= 2;						// Maximum number of constant buffers in a attrib struct
inline constexpr int F_GPU_MAX_STORAGE_BINDINGS		= 8;						// Maximum number of storage buffers in a compute dispatch
inline constexpr int F_GPU_MAX_COLOR_ATTACHMENTS	= 8;						// Maximum number of color attachments in a render target
inline constexpr int F_GPU_MAX_TEXTURE_SIZE			= 1 << 14;					// Maximum texture size (16384x16384)
inline constexpr int F_GPU_MAX_MIP_LEVELS			= 14;						// Maximum number of mipmap levels
inline constexpr int F_GPU_MAX_SHADER_FLAGS			= 8;						// Maximum number of shader combination flags (2^8 = 256 combinations)
inline constexpr int F_GPU_TEXTURE_BIT_ZFMT			= 0x40;						// Bit to indicate depth format
inline constexpr int F_GPU_TEXTURE_BIT_MIPMAP		= 0x20;						// Bit set if filter has mipmapping

// GPU vendor
enum FGpuVendor
{
	F_GPU_VENDOR_AMD,
	F_GPU_VENDOR_INTEL,
	F_GPU_VENDOR_NVIDIA,
	F_GPU_VENDOR_UNKNOWN,
};

// Clear flags
enum FGpuClearFlag
{
	F_GPU_CLEAR_COLOR						= F_BIT(0),							// Clear color buffer
	F_GPU_CLEAR_DEPTH						= F_BIT(1),							// Clear depth buffer
	F_GPU_CLEAR_STENCIL						= F_BIT(2),							// Clear stencil buffer
	F_GPU_LOAD_COLOR						= F_BIT(3),							// Preserve previous color contents
	F_GPU_LOAD_DEPTH						= F_BIT(4),							// Preserve previous depth contents
	F_GPU_LOAD_STENCIL						= F_BIT(5),							// Preserve previous stencil contents
};

// Primitives
enum FGpuPrimitive
{
	F_GPU_PRIMITIVE_LINE_LIST,
	F_GPU_PRIMITIVE_POINT_LIST,
	F_GPU_PRIMITIVE_TRIANGLE_LIST,
	F_GPU_PRIMITIVE_TRIANGLE_STRIP,
};

// Raster modes
enum FGpuRasterMode
{
	F_GPU_RASTERMODE_WIRE,														// Raster primitives as lines
	F_GPU_RASTERMODE_FILL,														// Raster filled primitives
};

// Cull mode
enum FGpuCullMode
{
	F_GPU_CULL_NONE,
	F_GPU_CULL_BACK,
	F_GPU_CULL_FRONT,
};

// Texture types
enum FGpuTextureType
{
	F_GPU_TEXTURE_2D,															// 2D texture
	F_GPU_TEXTURE_2D_ARRAY,														// 2D texture array
	F_GPU_TEXTURE_3D,															// 3D texture
	F_GPU_TEXTURE_CUBE,															// Cube texture
};

// Cube map face indices
enum FGpuCubeFace
{
	F_GPU_CUBE_FACE_POSITIVE_X,													// +X face
	F_GPU_CUBE_FACE_NEGATIVE_X,													// -X face
	F_GPU_CUBE_FACE_POSITIVE_Y,													// +Y face
	F_GPU_CUBE_FACE_NEGATIVE_Y,													// -Y face
	F_GPU_CUBE_FACE_POSITIVE_Z,													// +Z face
	F_GPU_CUBE_FACE_NEGATIVE_Z,													// -Z face
	F_GPU_CUBE_FACE_COUNT
};

// Texture formats
enum FGpuTextureFormat
{
	F_GPU_TEXTURE_FORMAT_R8,													// 1-channel 8-bit
	F_GPU_TEXTURE_FORMAT_RG8,													// 2-channel 8-bit
	F_GPU_TEXTURE_FORMAT_RGBA8,													// 4-channel 8-bit
	F_GPU_TEXTURE_FORMAT_R16,													// 1-channel 16-bit
	F_GPU_TEXTURE_FORMAT_RG16,													// 2-channel 16-bit
	F_GPU_TEXTURE_FORMAT_RGBA16,												// 4-channel 16-bit
	F_GPU_TEXTURE_FORMAT_RGB10_A2,												// 10-10-10-2 packed

	F_GPU_TEXTURE_FORMAT_SRGB8_A8,												// 4-channel 8-bit sRGB + alpha

	F_GPU_TEXTURE_FORMAT_R16F,													// 1-channel 16-bit float
	F_GPU_TEXTURE_FORMAT_RG16F,													// 2-channel 16-bit float
	F_GPU_TEXTURE_FORMAT_RGBA16F,												// 4-channel 16-bit float

	F_GPU_TEXTURE_FORMAT_R32F,													// 1-channel 32-bit float
	F_GPU_TEXTURE_FORMAT_RG32F,													// 2-channel 32-bit float
	F_GPU_TEXTURE_FORMAT_RGBA32F,												// 4-channel 32-bit float

	F_GPU_TEXTURE_FORMAT_R11F_G11F_B10F,										// 11-11-10 packed float

	F_GPU_TEXTURE_FORMAT_R16UI,													// 1-channel 16-bit unsigned integer
	F_GPU_TEXTURE_FORMAT_R32UI,													// 1-channel 32-bit unsigned integer
	F_GPU_TEXTURE_FORMAT_RGBA8UI,												// 4-channel 8-bit unsigned integer
	F_GPU_TEXTURE_FORMAT_RGBA16UI,												// 4-channel 16-bit unsigned integer
	F_GPU_TEXTURE_FORMAT_RGBA32UI,												// 4-channel 32-bit unsigned integer

	F_GPU_TEXTURE_FORMAT_R32I,													// 1-channel 32-bit signed integer
	F_GPU_TEXTURE_FORMAT_RGBA32I,												// 4-channel 32-bit signed integer

	F_GPU_TEXTURE_FORMAT_Z16 				= F_GPU_TEXTURE_BIT_ZFMT,			// 16-bit depth
	F_GPU_TEXTURE_FORMAT_Z24,													// 24-bit depth
	F_GPU_TEXTURE_FORMAT_Z32F,													// 32-bit float depth
	F_GPU_TEXTURE_FORMAT_Z24_S8,												// 24-bit depth + 8-bit stencil
	F_GPU_TEXTURE_FORMAT_Z32F_S8,												// 32-bit float depth + 8-bit stencil
};

// Texture wrap
enum FGpuTextureWrap
{
	F_GPU_TEXTURE_WRAP_REPEAT,													// Repeat texture
	F_GPU_TEXTURE_WRAP_CLAMP,													// Clamp to texture edges
};

// Texture filters
enum FGpuTextureFilter
{
	F_GPU_TEXTURE_FILTER_NEAREST			= 0x01,								// Simple point sampling
	F_GPU_TEXTURE_FILTER_NEAREST_MIPMAP		= 0x02 | F_GPU_TEXTURE_BIT_MIPMAP,	// Simple point sampling with linear mipmap sampling
	F_GPU_TEXTURE_FILTER_BILINEAR			= 0x04,								// Bilinear sampling
	F_GPU_TEXTURE_FILTER_BILINEAR_MIPMAP	= 0x08 | F_GPU_TEXTURE_BIT_MIPMAP,	// Bilinear sampling with linear mipmap sampling
	F_GPU_TEXTURE_FILTER_SHADOW				= 0x10,								// Hardware PCF if available
};

// Texture flags
enum FGpuTextureFlag
{
	F_GPU_TEXTURE_FLAG_SHADOWMAP			= F_BIT(0),							// Texture is shadow map
	F_GPU_TEXTURE_FLAG_MIPMAPS				= F_BIT(1),							// Texture has mipmap levels allocated
	F_GPU_TEXTURE_FLAG_STORAGE_RW			= F_BIT(2),							// Texture supports read-write compute storage access
};

// Builtin samplers
enum FGpuBuiltinSampler
{
	F_GPU_SAMPLER_NEAREST,														// Nearest filter, repeat wrap
	F_GPU_SAMPLER_NEAREST_CLAMP,												// Nearest filter, clamp wrap
	F_GPU_SAMPLER_NEAREST_MIPMAP,																	// Nearest filter with mipmaps, repeat wrap
	F_GPU_SAMPLER_NEAREST_MIPMAP_CLAMP,														// Nearest filter with mipmaps, clamp wrap
	F_GPU_SAMPLER_BILINEAR,														// Bilinear filter, repeat wrap
	F_GPU_SAMPLER_BILINEAR_CLAMP,												// Bilinear filter, clamp wrap
	F_GPU_SAMPLER_BILINEAR_MIPMAP,												// Bilinear filter with mipmaps, repeat wrap
	F_GPU_SAMPLER_BILINEAR_MIPMAP_CLAMP,													// Bilinear filter with mipmaps, clamp wrap
	F_GPU_SAMPLER_SHADOW,														// Shadow map sampler (PCF compare, clamp wrap)
	F_GPU_SAMPLER_COUNT
};

// Tests
enum FGpuTest
{
	F_GPU_TEST_LESS,
	F_GPU_TEST_LESS_EQUAL,
	F_GPU_TEST_EQUAL,
	F_GPU_TEST_NOT_EQUAL,
	F_GPU_TEST_GREATER,
	F_GPU_TEST_GREATER_EQUAL,
	F_GPU_TEST_ALWAYS,
};

// Stencil operations
enum FGpuStencilOperation
{
	F_GPU_STENCILOP_ZERO,
	F_GPU_STENCILOP_KEEP,
	F_GPU_STENCILOP_REPLACE,
	F_GPU_STENCILOP_INCR,
	F_GPU_STENCILOP_DECR,
	F_GPU_STENCILOP_INCR_WRAP,
	F_GPU_STENCILOP_DECR_WRAP,
	F_GPU_STENCILOP_INVERT,
};

// Blend operations
enum FGpuBlendOperation
{
	F_GPU_BLEND_ZERO,
	F_GPU_BLEND_ONE,
	F_GPU_BLEND_SRCCOLOR,
	F_GPU_BLEND_INVSRCCOLOR,
	F_GPU_BLEND_SRCALPHA,
	F_GPU_BLEND_INVSRCALPHA,
	F_GPU_BLEND_DESTCOLOR,
	F_GPU_BLEND_INVDESTCOLOR,
	F_GPU_BLEND_DESTALPHA,
	F_GPU_BLEND_INVDESTALPHA,
};

// Pre-defined blend modes
enum FGpuBlendMode
{
	F_GPU_BLENDMODE_REPLACE,													// sc
	F_GPU_BLENDMODE_ADD,														// sc + dc
	F_GPU_BLENDMODE_SCREEN,														// sc + dc*(1-sc)
	F_GPU_BLENDMODE_MODULATE,													// sc * dc
	F_GPU_BLENDMODE_ALPHAADD,													// sc*sa + dc
	F_GPU_BLENDMODE_ALPHABLEND,													// sc*sa + dc*(1-sa)
	F_GPU_BLENDMODE_ALPHABLEND_PREMULT,											// sc + dc*(1-sa)
};

// Attribute flags
enum FGpuAttributeFlag
{
	F_RENDER_ATTRIBFLAG_CLIPPLANE0			= F_BIT(0),							// Clip plane 0
	F_RENDER_ATTRIBFLAG_CLIPPLANE1			= F_BIT(1),							// Clip plane 1
};

// Vertex attributes
// TODO: These are hardcoded and should probably be replaced with a more dynamic solution
enum FGpuVertexAttrib
{
	F_GPU_VATTRIB_POSITION,														// "VPosition"
	F_GPU_VATTRIB_NORMAL,														// "VNormal"
	F_GPU_VATTRIB_TANGENT,														// "VTangent"
	F_GPU_VATTRIB_TEXCOORD0,													// "VTexCoord0"
	F_GPU_VATTRIB_TEXCOORD1,													// "VTexCoord1"
	F_GPU_VATTRIB_COLOR,														// "VColor"
	F_GPU_MAX_VERTEX_ATTRIBS,
};

// Vertex attributes bits. Used for enabling/disabling vertex attributes
enum FGpuVertexAttribBit
{
	F_GPU_VATTRIB_BIT_POSITION				= F_BIT(0),
	F_GPU_VATTRIB_BIT_NORMAL				= F_BIT(1),
	F_GPU_VATTRIB_BIT_TANGENT				= F_BIT(2),
	F_GPU_VATTRIB_BIT_TEXCOORD0				= F_BIT(3),
	F_GPU_VATTRIB_BIT_TEXCOORD1				= F_BIT(4),
	F_GPU_VATTRIB_BIT_COLOR					= F_BIT(5)
};

// Buffer usage flags (combinable)
enum FGpuBufferUsage
{
	F_GPU_BUFFER_USAGE_VERTEX			= F_BIT(0),								// Vertex buffer
	F_GPU_BUFFER_USAGE_INDEX			= F_BIT(1),								// Index buffer
	F_GPU_BUFFER_USAGE_CONSTANT			= F_BIT(2),								// Constant/uniform buffer
	F_GPU_BUFFER_USAGE_STORAGE_READ		= F_BIT(3),								// Shader storage read
	F_GPU_BUFFER_USAGE_STORAGE_WRITE	= F_BIT(4),								// Shader storage write
	F_GPU_BUFFER_USAGE_INDIRECT			= F_BIT(5),								// Indirect draw/dispatch arguments
};

// Transfer buffer usage
enum class FGpuTransferBufferUsage
{
	UNASSIGNED,																	// Used for initialization only
	UPLOAD,																		// Upload
	DOWNLOAD																	// Download
};

// Swap interval / present mode
enum class FGpuSwapInterval
{
	VSYNC,																		// Wait for vblank, no tearing
	IMMEDIATE,																	// Present immediately with lowest latency but may tear
	MAILBOX,																	// Wait for vblank and replace the pending frame
};

// Data types
enum FGpuDataType
{
	F_GPU_DATATYPE_INT8,
	F_GPU_DATATYPE_INT16,
	F_GPU_DATATYPE_INT32,
	F_GPU_DATATYPE_UINT8,
	F_GPU_DATATYPE_UINT16,
	F_GPU_DATATYPE_UINT32,
	F_GPU_DATATYPE_FLOAT32,
};

// Buffer hint (how the buffer will be updated)
enum FGpuUsage
{
	F_GPU_USAGE_STATIC,															// Static usage. Fill once render many
	F_GPU_USAGE_DYNAMIC															// Dynamic usage. Fill many render many
};

// Command buffer flags
enum FGpuCommandBufferFlags
{
	F_GPU_CMDBUFFERFLAG_SORT				= F_BIT(0),							// Sort commands on priority and attributes
	F_GPU_CMDBUFFERFLAG_SYNC_GPU			= F_BIT(1),							// Wait for all GPU work to finish before Dispatch returns
};

// Memory barrier flags
enum FGpuBarrierFlags : uint32
{
	F_GPU_BARRIER_NONE						= 0,								// No barrier
	F_GPU_BARRIER_STORAGE					= F_BIT(0),							// Storage buffer reads (SSBO)
	F_GPU_BARRIER_SAMPLED_IMAGE				= F_BIT(1),							// Sampled texture reads (texture + sampler)
	F_GPU_BARRIER_STORAGE_IMAGE				= F_BIT(2),							// Image load/store
	F_GPU_BARRIER_UNIFORM					= F_BIT(3),							// Uniform/constant buffer reads
	F_GPU_BARRIER_INDIRECT					= F_BIT(4),							// Indirect draw/dispatch argument reads
	F_GPU_BARRIER_FRAMEBUFFER				= F_BIT(5),							// Render target / framebuffer access
	F_GPU_BARRIER_ALL						= ~uint32(0),						// All barriers
};

// ----------------------------------------------------------------
// Struct:		FGpuIndirectDrawArgs
// Description:	Arguments for indirect draw calls
// ----------------------------------------------------------------
struct FGpuIndirectDrawArgs
{
	uint32 m_nVertices = 0;														// Number of vertices to draw
	uint32 m_nInstances = 1;													// Number of instances to draw
	uint32 m_iFirstVertex = 0;													// First vertex for the draw command. Do not rely on this as a portable F_VERTEX_ID offset
	uint32 m_iFirstInstance = 0;												// First instance for the draw command. Not folded into F_INSTANCE_ID on all implementations
};

// ----------------------------------------------------------------
// Struct:		FGpuIndexedIndirectDrawArgs
// Description:	Arguments for indexed indirect draw calls
// ----------------------------------------------------------------
struct FGpuIndexedIndirectDrawArgs
{
	uint32 m_nIndices = 0;														// Number of indices to draw
	uint32 m_nInstances = 1;													// Number of instances to draw
	uint32 m_iFirstIndex = 0;													// First index in the index buffer
	int32 m_VertexOffset = 0;													// Base vertex added to each index before vertex fetch
	uint32 m_iFirstInstance = 0;												// First instance for the draw command. Not folded into F_INSTANCE_ID on all implementations
};

// ----------------------------------------------------------------
// Struct:		FGpuIndirectDispatchArgs
// Description:	Arguments for an indirect compute dispatch
// ----------------------------------------------------------------
struct FGpuIndirectDispatchArgs
{
	uint32 m_GroupCountX = 1;													// Number of workgroups in X
	uint32 m_GroupCountY = 1;													// Number of workgroups in Y
	uint32 m_GroupCountZ = 1;													// Number of workgroups in Z
};
F_ASSERT_STATIC(sizeof(FGpuIndirectDispatchArgs) == sizeof(uint32) * 3);

// ----------------------------------------------------------------
// Struct:		FGpuShaderConstants
// Description:	Shader constant data for one uniform binding slot
// ----------------------------------------------------------------
struct FGpuShaderConstants
{
	const void* m_pData = nullptr;
	uint32 m_Size = 0;
};

// ----------------------------------------------------------------
// Struct:		FGpuSwapchainDesc
// Description:	Swapchain settings recorded by the app and applied by the driver before the next acquire
// ----------------------------------------------------------------
struct FGpuSwapchainDesc
{
	bool operator == (const FGpuSwapchainDesc&) const = default;

	ivec2 m_Size = { 0, 0 };													// Size requested by the app, used where the surface leaves the size to the app
	FGpuSwapInterval m_SwapInterval = FGpuSwapInterval::VSYNC;					// Swap interval and present mode
};
