// ----------------------------------------------------------------
// File: gpu_opengl_context.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <glad/gl.h>
#include <framework/app/window.h>
#include <framework/base/cpu/numericlimits.h>
#include <framework/base/system/system.h>
#include <framework/graphics/gpu/gpu_geometry.h>
#include <framework/graphics/gpu/gpu_resourcemanager.h>
#include "gpu_opengl_config.h"
#include "gpu_opengl_context.h"
#include "gpu_opengl_buffer.h"
#include "gpu_opengl_fence.h"
#include "gpu_opengl_sampler.h"
#include "gpu_opengl_texture.h"
#include "gpu_opengl_transfer.h"
#include "gpu_opengl_framebuffer.h"
#include "gpu_opengl_translation.h"

// ----------------------------------------------------------------
// Function:	GL_DebugMessage
// Description:	N/A
// ----------------------------------------------------------------
static void GL_DebugMessage(GLenum /*source*/, GLenum /*type*/, GLuint /*id*/, GLenum severity, GLsizei /*length*/, const GLchar *message, const void */*userParam*/)
{
	if (severity == GL_DEBUG_SEVERITY_HIGH)
		FLog::Error("[OpenGLDrv] %s", message);
	else if (severity == GL_DEBUG_SEVERITY_MEDIUM)
		FLog::Warning("[OpenGLDrv] %s", message);
	else
		FLog::Info("[OpenGLDrv] %s", message);
}

// ----------------------------------------------------------------
// Function:	InsertMemoryBarrier
// Description:	Translates FGpuBarrierFlags to a OpenGL barrier
// ----------------------------------------------------------------
static void InsertMemoryBarrier(uint32 BarrierFlags)
{
	if (BarrierFlags != F_GPU_BARRIER_NONE)
	{
		GLbitfield GLBarrierBits = 0;

		if (BarrierFlags & F_GPU_BARRIER_STORAGE)
			GLBarrierBits |= GL_SHADER_STORAGE_BARRIER_BIT;
		if (BarrierFlags & F_GPU_BARRIER_SAMPLED_IMAGE)
			GLBarrierBits |= GL_TEXTURE_FETCH_BARRIER_BIT;
		if (BarrierFlags & F_GPU_BARRIER_STORAGE_IMAGE)
			GLBarrierBits |= GL_SHADER_IMAGE_ACCESS_BARRIER_BIT;
		if (BarrierFlags & F_GPU_BARRIER_UNIFORM)
			GLBarrierBits |= GL_UNIFORM_BARRIER_BIT;
		if (BarrierFlags & F_GPU_BARRIER_INDIRECT)
			GLBarrierBits |= GL_COMMAND_BARRIER_BIT;
		if (BarrierFlags & F_GPU_BARRIER_FRAMEBUFFER)
			GLBarrierBits |= GL_FRAMEBUFFER_BARRIER_BIT;

		glMemoryBarrier(GLBarrierBits);
	}
}

// ----------------------------------------------------------------
// Function:	FGpuContext_OpenGL
// Description:	N/A
// ----------------------------------------------------------------
FGpuContext_OpenGL::FGpuContext_OpenGL() = default;

// ----------------------------------------------------------------
// Function:	~FGpuContext_OpenGL
// Description:	N/A
// ----------------------------------------------------------------
FGpuContext_OpenGL::~FGpuContext_OpenGL() = default;

// ----------------------------------------------------------------
// Function:	Create
// Description:	N/A
// ----------------------------------------------------------------
bool FGpuContext_OpenGL::Create(FWindow* pWindow, const FGpuContextDesc& Info)
{
	F_ASSERT(m_ResourceManager == nullptr);
	m_ResourceManager.Reset(new FGpuResourceManager(this, F_OPENGL_RESOURCE_MANAGER_CONFIG));
	m_SwapchainDesc.m_Size = pWindow->GetDrawableSize();
	m_SwapchainDesc.m_SwapInterval = Info.m_SwapInterval;
	m_pFramebuffer = nullptr;

	// Detect driver vendor
	DetectVendor();

	// Store API names
	m_Info.m_DisplayName.Format("OpenGL %d.%d", m_OpenGLVersion / 100, m_OpenGLVersion % 100 / 10);
	m_Info.m_ShortName.Format("OpenGL%d", m_OpenGLVersion / 100);

	// Fill in capabilities
	m_Capabilities.m_AlignmentIndexBuffer = 32;
	m_Capabilities.m_AlignmentVertexBuffer = 32;
	m_Capabilities.m_bSupportsStorageBuffer = m_OpenGLVersion >= 430;
	m_Capabilities.m_bSupportsComputeShader = m_OpenGLVersion >= 430;
	m_Capabilities.m_bSupportsHardwarePCF = m_Info.m_Vendor == F_GPU_VENDOR_NVIDIA || m_Info.m_Vendor == F_GPU_VENDOR_INTEL;
	m_Capabilities.m_bFramebufferOriginBottomLeft = true;

	glGetIntegerv(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT, &m_Capabilities.m_AlignmentConstantBuffer);

	if (m_Capabilities.m_bSupportsStorageBuffer)
		glGetIntegerv(GL_SHADER_STORAGE_BUFFER_OFFSET_ALIGNMENT, &m_Capabilities.m_AlignmentStorageBuffer);

	// Fill in transforms
	m_Transforms.m_ShadowBiasTransform = mat4::ConstructTranslation(vec3(0.5f, 0.5f, 0.5f));
	m_Transforms.m_ShadowBiasTransform.Scale(vec3(0.5f, 0.5f, 0.5f));

	// Enable debug output in OpenGL version 4.3 or higher
	if (Info.m_ValidationLevel > 0 && m_OpenGLVersion >= 430)
	{
		glEnable(GL_DEBUG_OUTPUT);
		glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
		glDebugMessageCallback(GL_DebugMessage, nullptr);
		glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DONT_CARE, 0, nullptr, GL_TRUE);
		glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DEBUG_SEVERITY_NOTIFICATION, 0, nullptr, GL_FALSE);
		glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DEBUG_SEVERITY_LOW, 0, nullptr, GL_FALSE);
	}

	// Initialize
	glEnable(GL_DEPTH_TEST);
	glEnable(GL_PROGRAM_POINT_SIZE);
	glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

	// Create shader registry
	if (m_ShaderRegistry == nullptr)
	{
		const FString OpenGLVersionString = FStringFormat("%d", m_OpenGLVersion);
		m_ShaderRegistry.Reset(new FGpuShaderRegistry_OpenGL(this, OpenGLVersionString));
	}

	// Constant scratch buffer for push constants
	m_ConstantScratch.m_Alignment = m_Capabilities.m_AlignmentConstantBuffer;
	m_ConstantScratch.m_pBuffer = static_cast<FGpuBuffer_OpenGL*>(CreateBuffer({F_GPU_BUFFER_USAGE_CONSTANT, F_GPU_USAGE_DYNAMIC, F_OPENGL_UNIFORM_BUFFER_SIZE}));

	// Transfer manager
	m_TransferManager.Reset(new FGpuTransferManager_OpenGL);

	// Create a global VAO and bind it
	GLuint hGlobalVAO;
	glGenVertexArrays(1, &hGlobalVAO);
	glBindVertexArray(hGlobalVAO);

	// Set default states
	ApplyAttrib(nullptr, &m_CachedState, true);
	SetViewport(ivec2(0, 0), m_SwapchainDesc.m_Size);

	return true;
}

// ----------------------------------------------------------------
// Function:	Destroy
// Description:	N/A
// ----------------------------------------------------------------
void FGpuContext_OpenGL::Destroy()
{
	WaitForGpuIdle();

	// Delete constant scratch buffer
	delete m_ConstantScratch.m_pBuffer;
	m_ConstantScratch.m_pBuffer = nullptr;

	// Destroy sampler presets and queued resources while the GL context is still valid
	DestroyBuiltinSamplers();
	m_ResourceManager.Reset();

	// Destroy shader registry
	if (m_ShaderRegistry)
	{
		m_ShaderRegistry->UnloadShaders();
		m_ShaderRegistry.Reset();
	}

	// Destroy transfer manager
	m_TransferManager.Reset();
}

// ----------------------------------------------------------------
// Function:	StageShaderBinary
// Description:	N/A
// ----------------------------------------------------------------
void FGpuContext_OpenGL::StageShaderBinary(FGpuShaderBinary&& Binary)
{
	m_ShaderRegistry->StageShaderBinary(FMove(Binary));
}

// ----------------------------------------------------------------
// Function:	CommitShaderBinaries
// Description:	N/A
// ----------------------------------------------------------------
void FGpuContext_OpenGL::CommitShaderBinaries()
{
	Activate();

	if (m_ShaderRegistry->CommitStagedShaderBinaries())
		m_hLastProgram = 0;
}

// ----------------------------------------------------------------
// Function:	Dispatch
// Description:	N/A
// ----------------------------------------------------------------
void FGpuContext_OpenGL::Dispatch(FGpuCommandBufferDesc& Buffer)
{
	F_UNUSED const auto InitialBeginRenderCount = m_BeginRenderCount;

	m_DispatchDepth++;

	// Sort command buffer if requested
	SortCommandBuffer(Buffer);

	// At the outermost Dispatch, create queued resources and drain any uploads that were queued from a non-GL thread
	if (m_DispatchDepth == 1)
	{
		m_ResourceManager->Process();
		static_cast<FGpuTransferManager_OpenGL&>(*m_TransferManager).FlushQueuedUploads();
	}

	// Reset constant scratch buffer at the outermost dispatch only
	if (m_DispatchDepth == 1)
	{
		m_ConstantScratch.m_Offset = 0;
		m_ConstantScratch.m_pBuffer->Orphan();
	}

	// Cached viewport state
	uint64 ViewportCache = 0;

	for (int i = 0; i < Buffer.m_nCommands; i++)
	{
		const FGpuCommand* pCommand = Buffer.m_ppCommands[i];

		// Update viewport if necessary
		if (pCommand->m_Viewport && pCommand->m_Viewport != ViewportCache)
		{
			const ivec2 ViewportPosition{pCommand->m_ViewportX, pCommand->m_ViewportY};
			const ivec2 ViewportDimensions{pCommand->m_ViewportW, pCommand->m_ViewportH};
			SetViewport(ViewportPosition, ViewportDimensions);
			ViewportCache = pCommand->m_Viewport;
		}

		switch (pCommand->m_Type)
		{
			case F_GPU_COMMAND_CHAIN:
			{
				const FGpuCommand_Chain* pCommandData = (FGpuCommand_Chain*)pCommand;
				FGpuCommandBufferDesc ChainCommandBuffer(pCommandData->m_ppCommands, pCommandData->m_nCommands, 0);
				Dispatch(ChainCommandBuffer);
				break;
			}
			case F_GPU_COMMAND_BEGIN_RENDER:
			{
				const FGpuCommand_BeginRender* pCommandData = (FGpuCommand_BeginRender*)pCommand;
				const auto ClearFlags = pCommandData->m_ClearFlags;

				InsertMemoryBarrier(pCommandData->m_BarrierFlags);

				if (pCommandData->m_pFramebuffer == nullptr && pCommandData->m_pSwapchainDesc != nullptr)
					ApplySwapchainDesc(*pCommandData->m_pSwapchainDesc);

				SetFramebuffer(pCommandData->m_pFramebuffer, pCommandData->m_ColorAttachmentMipLevel, pCommandData->m_ColorAttachmentLayer);
				ViewportCache = 0; // Reset viewport cache

				if (ClearFlags)
				{
					if (ClearFlags & F_GPU_CLEAR_COLOR)
						glClearColor(pCommandData->m_Color.GetRedF32(), pCommandData->m_Color.GetGreenF32(), pCommandData->m_Color.GetBlueF32(), pCommandData->m_Color.GetAlphaF32());
					if (ClearFlags & F_GPU_CLEAR_DEPTH)
						glClearDepth(pCommandData->m_Depth);
					if (ClearFlags & F_GPU_CLEAR_STENCIL)
						glClearStencil(pCommandData->m_Stencil);

					Clear(ClearFlags);
				}

				m_BeginRenderCount++;
				break;
			}
			case F_GPU_COMMAND_RENDER_GEOMETRY:
			{
				if (m_BeginRenderCount <= 0)
					LogBeginEndRenderMismatch(Buffer.m_ppCommands, Buffer.m_nCommands, i);
				const FGpuCommand_Geometry* pCommandData = (FGpuCommand_Geometry*)pCommand;
				InsertMemoryBarrier(pCommandData->m_BarrierFlags);
				RenderGeometry(pCommandData);
				break;
			}
			case F_GPU_COMMAND_END_RENDER:
			{
				if (m_BeginRenderCount <= 0)
					LogBeginEndRenderMismatch(Buffer.m_ppCommands, Buffer.m_nCommands, i);
				if (--m_BeginRenderCount == 0 && m_pFramebuffer == nullptr)
					PageFlip();
				break;
			}
			case F_GPU_COMMAND_COPY_BUFFER:
			{
				const FGpuCommand_CopyBuffer* pCommandData = (const FGpuCommand_CopyBuffer*)pCommand;
				FGpuBuffer* pGpuBuffer = pCommandData->m_pGpuBuffer;
				FGpuTransferBuffer_OpenGL* pTransfer = static_cast<FGpuTransferBuffer_OpenGL*>(pCommandData->m_pTransferBuffer);

				size_t ResolvedBufferOffset = 0;
				FGpuBuffer_OpenGL* pBufferGL = FGpuBuffer_OpenGL::Get(pGpuBuffer, ResolvedBufferOffset);

				const size_t Size = pCommandData->m_Size ? pCommandData->m_Size : pGpuBuffer->GetSize();
				const size_t GpuBufferOffset = pCommandData->m_GpuBufferOffset + ResolvedBufferOffset;

				glBindBuffer(pBufferGL->GetTargetGL(), pBufferGL->GetBufferGL());

				if (pTransfer->GetUsage() == FGpuTransferBufferUsage::UPLOAD)
				{
					// Upload data
					glBufferSubData(pBufferGL->GetTargetGL(), GpuBufferOffset, Size, pTransfer->GetData() + pCommandData->m_TransferOffset);
				}
				else
				{
					// Download data
					glGetBufferSubData(pBufferGL->GetTargetGL(), GpuBufferOffset, Size, pTransfer->GetData() + pCommandData->m_TransferOffset);
				}
				break;
			}
			case F_GPU_COMMAND_COPY_TEXTURE_TO_BUFFER:
			{
				const FGpuCommand_CopyTextureToBuffer* pCommandData = static_cast<const FGpuCommand_CopyTextureToBuffer*>(pCommand);
				FGpuTexture* pTexture = pCommandData->m_pTexture;
				if (pTexture == nullptr || !pTexture->IsResident() || pCommandData->m_MipLevel < 0 || pCommandData->m_MipLevel >= pTexture->GetNumMipLevels())
				{
					F_ASSERT_MSG(false, "COPY_TEXTURE_TO_BUFFER requires a resident texture and valid mip level");
					break;
				}

				const FGpuTexture_OpenGL* pTextureGL = FGpuTexture_OpenGL::Get(pTexture);
				FGpuTransferBuffer_OpenGL* pTransfer = static_cast<FGpuTransferBuffer_OpenGL*>(pCommandData->m_pTransferBuffer);

				// Residency only means the texture is not a queued proxy, the GL object is created lazily by Realize
				F_ASSERT_MSG(pTextureGL->GetTextureGL() != 0, "COPY_TEXTURE_TO_BUFFER source was never realized, it has to be rendered to or bound first");

				const FGpuTextureFormat Format = pTextureGL->GetFormat();
				const int Width = pTextureGL->GetMipWidth(pCommandData->m_MipLevel);
				const int Height = pTextureGL->GetMipHeight(pCommandData->m_MipLevel);
				const int BytesPerPixel = FGpuTexture::GetFormatBytesPerPixel(Format);
				const int RowPitch = Width * BytesPerPixel;
				const GLsizei BufferSize = RowPitch * Height;

				// glGetTexImage has no size argument and writes the whole mip level
				if (pTransfer->GetSize() < size_t(BufferSize))
				{
					F_ASSERT_MSG(false, "COPY_TEXTURE_TO_BUFFER transfer buffer is smaller than the mip level");
					break;
				}

				if (m_OpenGLVersion >= 450)
				{
					glGetTextureSubImage(
						pTextureGL->GetTextureGL(),
						pCommandData->m_MipLevel,
						0, 0, pCommandData->m_Layer,
						Width, Height, 1,
						FGpuTranslation_OpenGL::ToTextureBaseFormat(Format),
						FGpuTranslation_OpenGL::ToTextureType(Format),
						BufferSize,
						pTransfer->GetData()
					);
				}
				else if (!pTextureGL->ReadData(pTransfer->GetData(), pCommandData->m_MipLevel, pCommandData->m_Layer))
				{
					F_ASSERT_MSG(false, "COPY_TEXTURE_TO_BUFFER cannot read an array or 3D texture before OpenGL 4.5");
					break;
				}

				// OpenGL origin is bottom-left so flip rows to match top-left convention
				uint8* pData = pTransfer->GetData();
				for (int iTop = 0, iBottom = Height - 1; iTop < iBottom; iTop++, iBottom--)
				{
					uint8* pTop = pData + iTop * RowPitch;
					uint8* pBottom = pData + iBottom * RowPitch;
					for (int x = 0; x < RowPitch; x++)
						FSwap(pTop[x], pBottom[x]);
				}
				break;
			}
			case F_GPU_COMMAND_DISPATCH_COMPUTE:
			{
				const FGpuCommand_DispatchCompute* pCommandData = static_cast<const FGpuCommand_DispatchCompute*>(pCommand);
				const FGpuComputeAttrib* pComputeAttrib = pCommandData->m_pComputeAttrib;
				F_ASSERT(pComputeAttrib != nullptr);

				const GLuint hProgram = m_ShaderRegistry->GetShader(pComputeAttrib->m_Shader.GetHash(), pComputeAttrib->m_ShaderCombination);
				if (hProgram == 0)
					break;

				glUseProgram(hProgram);

				// Bind read-write storage buffers (SSBO) to slots 0-7
				for (int iBuffer = 0; iBuffer < F_GPU_MAX_STORAGE_BINDINGS; iBuffer++)
				{
					FGpuBuffer* pBuffer = pComputeAttrib->m_pStorageBuffersRW[iBuffer];
					if (pBuffer == nullptr)
						continue;

					FGpuBuffer_OpenGL* pBufferGL = FGpuBuffer_OpenGL::Get(pBuffer);
					glBindBufferBase(GL_SHADER_STORAGE_BUFFER, iBuffer, pBufferGL->GetBufferGL());
				}

				// Bind read-only storage buffers (SSBO) to slots 8-15
				for (int iBuffer = 0; iBuffer < F_GPU_MAX_STORAGE_BINDINGS; iBuffer++)
				{
					FGpuBuffer* pBuffer = pComputeAttrib->m_pStorageBuffers[iBuffer];
					if (pBuffer == nullptr)
						continue;

					FGpuBuffer_OpenGL* pBufferGL = FGpuBuffer_OpenGL::Get(pBuffer);
					glBindBufferBase(GL_SHADER_STORAGE_BUFFER, F_GPU_MAX_STORAGE_BINDINGS + iBuffer, pBufferGL->GetBufferGL());
				}

				// Bind uniform buffers
				for (int iConstantBuffer = 0; iConstantBuffer < F_GPU_MAX_CONSTANT_BINDINGS; iConstantBuffer++)
				{
					const FGpuShaderConstants& Constants = pComputeAttrib->m_ShaderConstants[iConstantBuffer];
					if (!Constants.m_pData)
						continue;

					const size_t AlignedSize = FAlignUp(size_t(Constants.m_Size), m_ConstantScratch.m_Alignment);
					if (m_ConstantScratch.m_Offset + AlignedSize > F_OPENGL_UNIFORM_BUFFER_SIZE)
						FLog::FatalError("[OpenGLDrv] Constant scratch buffer overflow (%zu bytes requested)", m_ConstantScratch.m_Offset + AlignedSize);

					FGpuBuffer_OpenGL* pScratchBufferGL = m_ConstantScratch.m_pBuffer;
					pScratchBufferGL->Update(Constants.m_pData, m_ConstantScratch.m_Offset, Constants.m_Size);
					glBindBufferRange(GL_UNIFORM_BUFFER, iConstantBuffer, pScratchBufferGL->GetBufferGL(), GLintptr(m_ConstantScratch.m_Offset), GLsizeiptr(Constants.m_Size));
					m_ConstantScratch.m_Offset += AlignedSize;
				}

				// Bind storage textures
				for (int iTexture = 0; iTexture < F_GPU_MAX_TEXTURE_BINDINGS; iTexture++)
				{
					FGpuTexture_OpenGL* pTextureGL = FGpuTexture_OpenGL::Get(pComputeAttrib->m_pStorageTexturesRW[iTexture]);
					if (pTextureGL == nullptr)
						continue;

					RealizeTexture(pTextureGL);
					glBindImageTexture(iTexture, pTextureGL->GetTextureGL(), pComputeAttrib->m_aStorageTextureRWMipLevels[iTexture], GL_FALSE, 0, GL_READ_WRITE, FGpuTranslation_OpenGL::ToTextureInternalFormat(pTextureGL->GetFormat()));
				}

				// Bind textures and samplers
				for (int iTexture = 0; iTexture < F_GPU_MAX_TEXTURE_BINDINGS; iTexture++)
				{
					FGpuTexture_OpenGL* pTextureGL = FGpuTexture_OpenGL::Get(pComputeAttrib->m_pTextures[iTexture]);
					if (pTextureGL == nullptr)
						continue;

					glActiveTexture(GL_TEXTURE0 + iTexture);
					glBindTexture(GL_TEXTURE_2D, pTextureGL->GetTextureGL());

					FGpuSampler_OpenGL* pSamplerGL = GetResolvedSampler(pComputeAttrib, iTexture);

					if (pSamplerGL)
					{
						pSamplerGL->Realize();
						glBindSampler(iTexture, pSamplerGL->GetSamplerGL());
					}
				}

				// Dispatch compute
				if (pCommandData->m_pIndirectBuffer)
				{
					// Dispatch with indirect args
					size_t IndirectBufferOffset = 0;
					FGpuBuffer_OpenGL* pIndirectBufferGL = FGpuBuffer_OpenGL::Get(pCommandData->m_pIndirectBuffer, IndirectBufferOffset);

					glBindBuffer(GL_DISPATCH_INDIRECT_BUFFER, pIndirectBufferGL->GetBufferGL());
					glDispatchComputeIndirect(GLintptr(pCommandData->m_IndirectOffset + IndirectBufferOffset));
					glBindBuffer(GL_DISPATCH_INDIRECT_BUFFER, 0);
				}
				else
				{
					// Dispatch with directs args
					glDispatchCompute(pCommandData->m_GroupCountX, pCommandData->m_GroupCountY, pCommandData->m_GroupCountZ);
				}
				m_Stat.AddComputeDispatch();

				// Memory barrier
				InsertMemoryBarrier(pCommandData->m_BarrierFlags);

				break;
			}
			case F_GPU_COMMAND_END_FRAME:
			{
				m_ResourceManager->ResetFrameBudget();
				FlushDeleteQueue();
				break;
			}
		}
	}

	F_ASSERT_MSG(m_BeginRenderCount == InitialBeginRenderCount, "Mismatching begin/end render commands");

	// Insert a fence so we can detect when this submission is complete
	const GLsync hSync = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
	m_PendingSyncs.PushBack({ hSync, m_LastSubmittedId.fetch_add(1, std::memory_order_release) + 1 });

	if (Buffer.m_Flags & F_GPU_CMDBUFFERFLAG_SYNC_GPU)
		WaitForGpuIdle();

	// A nested dispatch counts towards the outermost command buffer
	if (m_DispatchDepth == 1)
		m_Stat.EndDispatch(m_ConstantScratch.m_Offset, F_OPENGL_UNIFORM_BUFFER_SIZE);

	m_DispatchDepth--;
}

// ----------------------------------------------------------------
// Function:	DispatchAndFence
// Description:	Dispatch command buffer and return a user-owned fence
// ----------------------------------------------------------------
FGpuFence* FGpuContext_OpenGL::DispatchAndFence(FGpuCommandBufferDesc& Buffer)
{
	Dispatch(Buffer);

	const GLsync Sync = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
	return new FGpuFence_OpenGL(Sync);
}

// ----------------------------------------------------------------
// Function:	WaitForGpuIdle
// Description:	Wait for all pending GPU work to complete
// ----------------------------------------------------------------
void FGpuContext_OpenGL::WaitForGpuIdle()
{
	glFinish();

	for (LPendingSync& rPending : m_PendingSyncs)
	{
		glDeleteSync(rPending.m_Sync);
		m_LastCompletedId = rPending.m_SubmitId;
	}
	m_PendingSyncs.Clear();
}

// ----------------------------------------------------------------
// Function:	FlushDeleteQueue
// Description:	N/A
// ----------------------------------------------------------------
void FGpuContext_OpenGL::FlushDeleteQueue()
{
	PollCompletedSyncs();
	m_ResourceManager->FlushDeleteQueue(GetLastCompletedId(), F_OPENGL_RESOURCE_DELETE_CONFIG);
}

// ----------------------------------------------------------------
// Function:	Delete
// Description:	N/A
// ----------------------------------------------------------------
void FGpuContext_OpenGL::Delete(FGpuResource* pResource)
{
	if (!F_VERIFY_MSG(m_ResourceManager != nullptr, "GPU resource released after context destruction"))
		return;

	m_ResourceManager->EnqueueDelete(pResource, GetLastSubmittedId());
}

// ----------------------------------------------------------------
// Function:	CreateBuffer
// Description:	Allocate and create a GL buffer
// ----------------------------------------------------------------
FGpuBuffer* FGpuContext_OpenGL::CreateBuffer(const FGpuBufferDesc& Desc)
{
	if (Desc.m_CreateMode == FGpuResourceCreateMode::QUEUED && FGpuResourceManager::CanQueue(Desc))
		return m_ResourceManager->CreateBuffer(Desc);

	return new FGpuBuffer_OpenGL(this, Desc);
}

// ----------------------------------------------------------------
// Function:	CreateTransferBuffer
// Description:	N/A
// ----------------------------------------------------------------
FGpuTransferBuffer* FGpuContext_OpenGL::CreateTransferBuffer(const FGpuTransferBufferDesc& Desc)
{
	return new FGpuTransferBuffer_OpenGL(Desc);
}

// ----------------------------------------------------------------
// Function:	ApplySwapchainDesc
// Description:	N/A
// ----------------------------------------------------------------
void FGpuContext_OpenGL::ApplySwapchainDesc(const FGpuSwapchainDesc& Desc)
{
	if (Desc.m_SwapInterval != m_SwapchainDesc.m_SwapInterval)
		ApplySwapInterval(Desc.m_SwapInterval);

	m_SwapchainDesc = Desc;
}

// ----------------------------------------------------------------
// Function:	DetectVendor
// Description:	N/A
// ----------------------------------------------------------------
void FGpuContext_OpenGL::DetectVendor()
{
	const char* pVendorString = (const char*)glGetString(GL_VENDOR);
	const char* pVersionString = (const char*)glGetString(GL_VERSION);
	const char* pRendererString = (const char*)glGetString(GL_RENDERER);

	m_Info.m_DeviceName = pRendererString;

	if (FStringTools::Find(pVendorString, "NVIDIA") != -1)
		m_Info.m_Vendor = F_GPU_VENDOR_NVIDIA;
	else if (FStringTools::Find(pVendorString, "Intel") != -1)
		m_Info.m_Vendor = F_GPU_VENDOR_INTEL;
	else if (FStringTools::Find(pVendorString, "ATI") != -1 || FStringTools::Find(pVendorString, "AMD") != -1)
		m_Info.m_Vendor = F_GPU_VENDOR_AMD;
	else
		m_Info.m_Vendor = F_GPU_VENDOR_UNKNOWN;

	FLog::Info("[OpenGLDrv] GL_VENDOR: %s", pVendorString);
	FLog::Info("[OpenGLDrv] GL_VERSION: %s", pVersionString);
	FLog::Info("[OpenGLDrv] GL_RENDERER: %s", pRendererString);
}

// ----------------------------------------------------------------
// Function:	Clear
// Description:	N/A
// ----------------------------------------------------------------
void FGpuContext_OpenGL::Clear(int ClearFlags)
{
	const int glClearFlags = FGpuTranslation_OpenGL::ToClearFlags(ClearFlags);

	const bool bScissorSet = m_CachedState.m_ScissorRect != 0;
	const bool bSetDepthMask = (ClearFlags & F_GPU_CLEAR_DEPTH) && !m_CachedState.m_bWriteZ;
	const bool bSetColorMask = (ClearFlags & F_GPU_CLEAR_COLOR) && !m_CachedState.m_bWriteColor;

	if (bScissorSet)
		glDisable(GL_SCISSOR_TEST);
	if (bSetDepthMask)
		glDepthMask(1);
	if (bSetColorMask)
		glColorMask(1,1,1,1);

	glClear(glClearFlags);

	if (bScissorSet)
		glEnable(GL_SCISSOR_TEST);
	if (bSetDepthMask)
		glDepthMask(0);
	if (bSetColorMask)
		glColorMask(0,0,0,0);
}

// ----------------------------------------------------------------
// Function:	SetViewport
// Description:	N/A
// ----------------------------------------------------------------
void FGpuContext_OpenGL::SetViewport(const ivec2& Position, const ivec2& Dimensions)
{
	// Off-screen FBOs are treated as bottom-left-origin (top-left game coords pass through;
	// shader-side UV layout, shadow bias matrix and cascade tile offsets all assume this).
	// The GL backbuffer is genuinely bottom-up for window presentation, so for it we flip Y
	// to convert top-left game coords into GL window coords.
	if (m_pFramebuffer == nullptr)
		glViewport(Position.x, m_FramebufferHeight - Position.y - Dimensions.y, Dimensions.x, Dimensions.y);
	else
		glViewport(Position.x, Position.y, Dimensions.x, Dimensions.y);

	m_ViewportPos = Position;
	m_ViewportDim = Dimensions;
}

// ----------------------------------------------------------------
// Function:	SetFramebuffer
// Description:	N/A
// ----------------------------------------------------------------
void FGpuContext_OpenGL::SetFramebuffer(FGpuFramebuffer* pFramebuffer, int ColorAttachmentMipLevel, int ColorAttachmentLayer)
{
	m_pFramebuffer = pFramebuffer;

	if (pFramebuffer)
	{
		// Set framebuffer
		RealizeFramebuffer(pFramebuffer);

		FGpuFramebuffer_OpenGL* pFramebufferGL = static_cast<FGpuFramebuffer_OpenGL*>(pFramebuffer->GetNativeResource());
		pFramebufferGL->Bind(ColorAttachmentMipLevel, ColorAttachmentLayer);

		const uint DrawBuffersConstants[] =
		{
			GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1,
			GL_COLOR_ATTACHMENT2, GL_COLOR_ATTACHMENT3,
			GL_COLOR_ATTACHMENT4, GL_COLOR_ATTACHMENT5,
			GL_COLOR_ATTACHMENT6, GL_COLOR_ATTACHMENT7
		};

		const int nColorAttachments = pFramebuffer->GetNumColorAttachments();
		if (nColorAttachments > 0)
		{
			glDrawBuffers(nColorAttachments, DrawBuffersConstants);
			glReadBuffer(GL_COLOR_ATTACHMENT0);
		}
		else
		{
			glDrawBuffer(GL_NONE);
			glReadBuffer(GL_NONE);
		}

		// Enable sRGB only when this FBO has an sRGB attachment
		bool bHasSRGBAttachment = false;
		for (int i = 0; i < nColorAttachments; i++)
		{
			if (pFramebuffer->GetColorAttachment(i)->GetFormat() == F_GPU_TEXTURE_FORMAT_SRGB8_A8)
			{
				bHasSRGBAttachment = true;
				break;
			}
		}

		if (bHasSRGBAttachment)
			glEnable(GL_FRAMEBUFFER_SRGB);
		else
			glDisable(GL_FRAMEBUFFER_SRGB);

		m_FramebufferHeight = pFramebuffer->GetHeight() >> ColorAttachmentMipLevel;
	}
	else
	{
		if (m_Capabilities.m_bSwapchainSRGB)
			glEnable(GL_FRAMEBUFFER_SRGB);
		else
			glDisable(GL_FRAMEBUFFER_SRGB);
		glBindFramebuffer(GL_FRAMEBUFFER, 0);

		glDrawBuffer(GL_BACK);
		glReadBuffer(GL_BACK);

		m_FramebufferHeight = m_SwapchainDesc.m_Size.y;
	}
}

// ----------------------------------------------------------------
// Function:	ApplyAttrib
// Description:	N/A
// ----------------------------------------------------------------
void FGpuContext_OpenGL::ApplyAttrib(const FGpuGeometry* pGeometry, const FGpuGraphicsAttrib* pAttrib, bool bForce)
{
	GLuint hProgram = m_hLastProgram;
	bool bNewShader = false;

	// Shader
	if (hProgram == 0 || m_CachedState.m_Shader != pAttrib->m_Shader || m_CachedState.m_ShaderCombination != pAttrib->m_ShaderCombination)
	{
		m_CachedState.m_Shader = pAttrib->m_Shader;
		m_CachedState.m_ShaderCombination = pAttrib->m_ShaderCombination;

		hProgram = m_ShaderRegistry->GetShader(pAttrib->m_Shader.GetHash(), pAttrib->m_ShaderCombination);
		m_hLastProgram = hProgram;
		bNewShader = true;

		if (!bForce && hProgram == 0)
		{
			FLog::Warning("[OpenGLDrv] Shader not found (name='%s', combination=%u)", pAttrib->m_Shader.GetDebugString(), pAttrib->m_ShaderCombination);
			return;
		}
	}

	// Attrib flags
	if (m_CachedState.m_Flags != pAttrib->m_Flags || bForce)
	{
		m_CachedState.m_Flags = pAttrib->m_Flags;

		if (pAttrib->m_Flags & F_RENDER_ATTRIBFLAG_CLIPPLANE0)
			glEnable(GL_CLIP_DISTANCE0);
		else
			glDisable(GL_CLIP_DISTANCE0);

		if (pAttrib->m_Flags & F_RENDER_ATTRIBFLAG_CLIPPLANE1)
			glEnable(GL_CLIP_DISTANCE1);
		else
			glDisable(GL_CLIP_DISTANCE1);
	}

	// Z-Test
	if (m_CachedState.m_ZTest != pAttrib->m_ZTest || bForce)
	{
		m_CachedState.m_ZTest = pAttrib->m_ZTest;
		FGpuTranslation_OpenGL::ApplyZTest(m_CachedState.m_ZTest);
	}
	// Cull mode
	if (m_CachedState.m_FaceCull != pAttrib->m_FaceCull || bForce)
	{
		m_CachedState.m_FaceCull = pAttrib->m_FaceCull;
		FGpuTranslation_OpenGL::ApplyCullMode(m_CachedState.m_FaceCull);
	}
	// Blend mode
	if (m_CachedState.m_BlendMode != pAttrib->m_BlendMode || bForce)
	{
		m_CachedState.m_BlendMode = pAttrib->m_BlendMode;
		FGpuTranslation_OpenGL::ApplyBlendMode(m_CachedState.m_BlendMode);
	}
	// Raster mode
	if (m_CachedState.m_RasterMode != pAttrib->m_RasterMode || bForce)
	{
		m_CachedState.m_RasterMode = pAttrib->m_RasterMode;
		FGpuTranslation_OpenGL::ApplyRasterMode(m_CachedState.m_RasterMode);
	}
	// Depth offset
	if (m_CachedState.m_DepthOffset != pAttrib->m_DepthOffset || bForce)
	{
		m_CachedState.m_DepthOffset = pAttrib->m_DepthOffset;
		if (m_CachedState.m_DepthOffset)
		{
			glEnable(GL_POLYGON_OFFSET_FILL);
			glPolygonOffset(float32(m_CachedState.m_DepthOffset >> 8), float32(m_CachedState.m_DepthOffset & 0xFF));
		}
		else
			glDisable(GL_POLYGON_OFFSET_FILL);
	}
	// Z-Write
	if (m_CachedState.m_bWriteZ != pAttrib->m_bWriteZ || bForce)
	{
		m_CachedState.m_bWriteZ = pAttrib->m_bWriteZ;
		if (m_CachedState.m_bWriteZ)
			glDepthMask(1);
		else
			glDepthMask(0);
	}
	// Color write
	if (m_CachedState.m_bWriteColor != pAttrib->m_bWriteColor || bForce)
	{
		m_CachedState.m_bWriteColor = pAttrib->m_bWriteColor;
		if (m_CachedState.m_bWriteColor)
			glColorMask(1, 1, 1, 1);
		else
			glColorMask(0, 0, 0, 0);
	}
	// Scissor rects are top-left based. The swapchain viewport is flipped by SetViewport so rects are flipped against
	// the swapchain height. An off-screen viewport is not flipped but NDC.y=+1 still lands at its high GL rows, so its
	// content is upside down within the viewport and rects are flipped within it to line up with the rendered pixels
	const int ScissorFlipY = m_pFramebuffer != nullptr ? 2 * m_ViewportPos.y + m_ViewportDim.y : m_FramebufferHeight;
	if (m_CachedState.m_ScissorRect != pAttrib->m_ScissorRect || m_ScissorFlipY != ScissorFlipY || bForce)
	{
		m_CachedState.m_ScissorRect = pAttrib->m_ScissorRect;
		m_ScissorFlipY = ScissorFlipY;
		if (m_CachedState.m_ScissorRect)
		{
			const int MinX = (m_CachedState.m_ScissorRect) & 0x3FFF;
			const int MinY = (m_CachedState.m_ScissorRect >> 14) & 0x3FFF;
			const int MaxX = (m_CachedState.m_ScissorRect >> 28) & 0x3FFF;
			const int MaxY = (m_CachedState.m_ScissorRect >> 42) & 0x3FFF;

			glEnable(GL_SCISSOR_TEST);
			glScissor(MinX, ScissorFlipY - MaxY, MaxX - MinX, MaxY - MinY);
		}
		else
		{
			glDisable(GL_SCISSOR_TEST);
		}
	}
	// Stencil
	if (m_CachedState.m_bStencil != pAttrib->m_bStencil || bForce)
	{
		m_CachedState.m_bStencil = pAttrib->m_bStencil;
		if (m_CachedState.m_bStencil)
			glEnable(GL_STENCIL_TEST);
		else
			glDisable(GL_STENCIL_TEST);
	}
	if (m_CachedState.m_bStencil)
	{
		// Stencil mask
		if (m_CachedState.m_StencilMask != pAttrib->m_StencilMask || bForce)
		{
			m_CachedState.m_StencilMask = pAttrib->m_StencilMask;
			glStencilMask(m_CachedState.m_StencilMask);
		}
		// Stencil test back
		if (m_CachedState.m_StencilTestBack != pAttrib->m_StencilTestBack || bForce)
		{
			m_CachedState.m_StencilTestBack = pAttrib->m_StencilTestBack;

			const int Test = FGpuTranslation_OpenGL::ToStencilTest(FGpuTest(m_CachedState.m_StencilTestBack & 0x0F));
			const int Ref = (m_CachedState.m_StencilTestBack >> 4) & 0xFF;
			const int Mask = (m_CachedState.m_StencilTestBack >> 12) & 0xFF;

			glStencilFuncSeparate(GL_BACK, Test, Ref, Mask);
		}
		// Stencil test front
		if (m_CachedState.m_StencilTestFront != pAttrib->m_StencilTestFront || bForce)
		{
			m_CachedState.m_StencilTestFront = pAttrib->m_StencilTestFront;

			const int Test = FGpuTranslation_OpenGL::ToStencilTest(FGpuTest(m_CachedState.m_StencilTestFront & 0x0F));
			const int Ref = (m_CachedState.m_StencilTestFront >> 4) & 0xFF;
			const int Mask = (m_CachedState.m_StencilTestFront >> 12) & 0xFF;

			glStencilFuncSeparate(GL_FRONT, Test, Ref, Mask);
		}
		// Stencil operation back
		if (m_CachedState.m_StencilOpBack != pAttrib->m_StencilOpBack || bForce)
		{
			m_CachedState.m_StencilOpBack = pAttrib->m_StencilOpBack;

			const int StencilFail = FGpuTranslation_OpenGL::ToStencilOp(FGpuStencilOperation(m_CachedState.m_StencilOpBack  & 0xF));
			const int ZFail = FGpuTranslation_OpenGL::ToStencilOp(FGpuStencilOperation((m_CachedState.m_StencilOpBack >> 4) & 0xF));
			const int ZPass = FGpuTranslation_OpenGL::ToStencilOp(FGpuStencilOperation((m_CachedState.m_StencilOpBack >> 8) & 0xF));

			glStencilOpSeparate(GL_BACK, StencilFail, ZFail, ZPass);
		}
		// Stencil operation front
		if (m_CachedState.m_StencilOpFront != pAttrib->m_StencilOpFront || bForce)
		{
			m_CachedState.m_StencilOpFront = pAttrib->m_StencilOpFront;

			const int StencilFail = FGpuTranslation_OpenGL::ToStencilOp(FGpuStencilOperation(m_CachedState.m_StencilOpFront  & 0xF));
			const int ZFail = FGpuTranslation_OpenGL::ToStencilOp(FGpuStencilOperation((m_CachedState.m_StencilOpFront >> 4) & 0xF));
			const int ZPass = FGpuTranslation_OpenGL::ToStencilOp(FGpuStencilOperation((m_CachedState.m_StencilOpFront >> 8) & 0xF));

			glStencilOpSeparate(GL_FRONT, StencilFail, ZFail, ZPass);
		}
	}
	// Shader
	if (hProgram != 0)
	{
		if (bNewShader)
			glUseProgram(hProgram);

		for (int i = 0; i < F_GPU_MAX_CONSTANT_BINDINGS; i++)
		{
			const FGpuShaderConstants& Constants = pAttrib->m_ShaderConstants[i];
			if (Constants.m_pData)
			{
				const size_t AlignedSize = FAlignUp(size_t(Constants.m_Size), m_ConstantScratch.m_Alignment);
				if (m_ConstantScratch.m_Offset + AlignedSize > F_OPENGL_UNIFORM_BUFFER_SIZE)
					FLog::FatalError("[OpenGLDrv] Constant scratch buffer overflow (%zu bytes requested)", m_ConstantScratch.m_Offset + AlignedSize);

				FGpuBuffer_OpenGL* pScratchBufferGL = m_ConstantScratch.m_pBuffer;
				pScratchBufferGL->Update(Constants.m_pData, m_ConstantScratch.m_Offset, Constants.m_Size);
				glBindBufferRange(GL_UNIFORM_BUFFER, i, pScratchBufferGL->GetBufferGL(), GLintptr(m_ConstantScratch.m_Offset), GLsizeiptr(Constants.m_Size));
				m_ConstantScratch.m_Offset += AlignedSize;
			}
		}
	}
	// Vertex attributes
	if (pGeometry)
	{
		const uint32 VertexAttribUsageMask = pAttrib->m_VertexAttribUsageMask;
		size_t VertexBufferOffset = 0;
		FGpuBuffer_OpenGL::Get(pGeometry->GetVertexBuffer(), VertexBufferOffset);

		for (int i = 0; i < F_GPU_MAX_VERTEX_ATTRIBS; i++)
		{
			const FGpuGeometry::LVertexAttrib& VertexAttrib = pGeometry->GetVertexAttrib(i);

			if (VertexAttrib.m_bDeclared && (VertexAttribUsageMask & F_BIT(i)))
			{
				const pint ByteOffset = pint(VertexAttrib.m_Offset + VertexBufferOffset);
				const auto DataType = FGpuTranslation_OpenGL::ToDataType(FGpuDataType(VertexAttrib.m_DataType));

				glEnableVertexAttribArray(i);
				const bool bIntegerType = FGpuDataType(VertexAttrib.m_DataType) != F_GPU_DATATYPE_FLOAT32;
				if (bIntegerType && !VertexAttrib.m_bNormalize)
					glVertexAttribIPointer(i, VertexAttrib.m_nComponents, DataType, pGeometry->GetStride(), (void*)ByteOffset);
				else
					glVertexAttribPointer(i, VertexAttrib.m_nComponents, DataType, VertexAttrib.m_bNormalize, pGeometry->GetStride(), (void*)ByteOffset);
			}
			else
				glDisableVertexAttribArray(i);
		}
	}
	// Textures
	for (int i = 0; i < F_GPU_MAX_TEXTURE_BINDINGS; i++)
	{
		FGpuTexture_OpenGL* pTextureGL = FGpuTexture_OpenGL::Get(pAttrib->m_pTextures[i]);
		if (m_CachedState.m_pTextures[i] != pTextureGL || m_CachedState.m_pSamplers[i] != pAttrib->m_pSamplers[i] || bForce)
		{
			FGpuSampler_OpenGL* pSamplerGL = GetResolvedSampler(pAttrib, i);

			m_CachedState.m_pTextures[i] = pTextureGL;
			m_CachedState.m_pSamplers[i] = pAttrib->m_pSamplers[i];
			glActiveTexture(GL_TEXTURE0 + i);

			if (pTextureGL != nullptr)
			{
				RealizeTexture(pTextureGL);
				glBindTexture(pTextureGL->GetTargetGL(), pTextureGL->GetTextureGL());
			}
			else
			{
				glBindTexture(GL_TEXTURE_2D, 0);
			}

			if (pSamplerGL)
			{
				pSamplerGL->Realize();
				glBindSampler(i, pSamplerGL->GetSamplerGL());
			}
			else
			{
				glBindSampler(i, 0);
			}
		}
	}

	// Bind storage buffers (SSBO) if supported
	if (pAttrib && m_OpenGLVersion >= 430)
	{
		for (int i = 0; i < F_GPU_MAX_STORAGE_BINDINGS; i++)
		{
			FGpuBuffer* pBuffer = pAttrib->m_pStorageBuffers[i];
			if (pBuffer == nullptr)
				continue;

			FGpuBuffer_OpenGL* pBufferGL = FGpuBuffer_OpenGL::Get(pBuffer);
			glBindBufferBase(GL_SHADER_STORAGE_BUFFER, i, pBufferGL->GetBufferGL());
		}
	}
}

// ----------------------------------------------------------------
// Function:	RenderGeometry
// Description:	N/A
// ----------------------------------------------------------------
void FGpuContext_OpenGL::RenderGeometry(const FGpuCommand_Geometry* pCommand)
{
	// Skip the draw while the geometry buffers are still queued for creation
	if (!pCommand->m_pGeometry->IsResident())
		return;

	const FGpuGeometry* pGeometry = pCommand->m_pGeometry;
	const FGpuGraphicsAttrib* pAttrib = pCommand->m_pGraphicsAttrib;
	const GLenum PrimitiveGL = FGpuTranslation_OpenGL::ToPrimitive(pGeometry->GetPrimitive());

	if (pGeometry->GetIndexBuffer())
	{
		size_t IndexBufferOffset = 0;
		FGpuBuffer_OpenGL* pIndexBufferGL = FGpuBuffer_OpenGL::Get(pGeometry->GetIndexBuffer(), IndexBufferOffset);
		FGpuBuffer_OpenGL* pVertexBufferGL = FGpuBuffer_OpenGL::Get(pGeometry->GetVertexBuffer());
		const GLenum IndexTypeGL = FGpuTranslation_OpenGL::ToDataType(pGeometry->GetIndexType());
		const size_t IndexSize = pGeometry->GetIndexType() == F_GPU_DATATYPE_UINT32 ? sizeof(uint32) : sizeof(uint16);
		const void* pFirstIndex = (const void*)(IndexBufferOffset + pGeometry->GetFirst() * IndexSize);

		glBindBuffer(GL_ARRAY_BUFFER, pVertexBufferGL->GetBufferGL());
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, pIndexBufferGL->GetBufferGL());

		ApplyAttrib(pGeometry, pAttrib, false);

		if (pCommand->m_pIndirectBuffer)
		{
			// Draw indexed indirect
			size_t IndirectBufferOffset = 0;
			FGpuBuffer_OpenGL* pIndirectBufferGL = FGpuBuffer_OpenGL::Get(pCommand->m_pIndirectBuffer, IndirectBufferOffset);
			const size_t Offset = pCommand->m_IndirectOffset + IndirectBufferOffset;
			glBindBuffer(GL_DRAW_INDIRECT_BUFFER, pIndirectBufferGL->GetBufferGL());
			glMultiDrawElementsIndirect(PrimitiveGL, IndexTypeGL, (void*)Offset, pCommand->m_nDrawCount, 0);
			glBindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);
		}
		else if (pCommand->m_nInstances > 1)
		{
			// Draw indexed instanced
			glDrawElementsInstanced(PrimitiveGL, pGeometry->GetCount(), IndexTypeGL, pFirstIndex, pCommand->m_nInstances);
		}
		else
		{
			// Draw indexed
			glDrawElements(PrimitiveGL, pGeometry->GetCount(), IndexTypeGL, pFirstIndex);
		}
	}
	else
	{
		FGpuBuffer_OpenGL* pVertexBufferGL = FGpuBuffer_OpenGL::Get(pGeometry->GetVertexBuffer());

		glBindBuffer(GL_ARRAY_BUFFER, pVertexBufferGL->GetBufferGL());

		ApplyAttrib(pGeometry, pAttrib, false);

		if (pCommand->m_pIndirectBuffer)
		{
			// Draw indirect
			size_t IndirectBufferOffset = 0;
			FGpuBuffer_OpenGL* pIndirectBufferGL = FGpuBuffer_OpenGL::Get(pCommand->m_pIndirectBuffer, IndirectBufferOffset);
			const size_t Offset = pCommand->m_IndirectOffset + IndirectBufferOffset;
			glBindBuffer(GL_DRAW_INDIRECT_BUFFER, pIndirectBufferGL->GetBufferGL());
			glMultiDrawArraysIndirect(PrimitiveGL, (void*)Offset, pCommand->m_nDrawCount, 0);
			glBindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);
		}
		else if (pCommand->m_nInstances > 1)
		{
			// Draw instanced
			glDrawArraysInstanced(PrimitiveGL, pGeometry->GetFirst(), pGeometry->GetCount(), pCommand->m_nInstances);
		}
		else
		{
			// Draw
			glDrawArrays(PrimitiveGL, pGeometry->GetFirst(), pGeometry->GetCount());
		}
	}

	m_Stat.AddGeometryCommand();
}

// ----------------------------------------------------------------
// Function:	CreateTexture
// Description:	N/A
// ----------------------------------------------------------------
FGpuTexture* FGpuContext_OpenGL::CreateTexture(const FGpuTextureDesc& Desc)
{
	if (Desc.m_CreateMode == FGpuResourceCreateMode::QUEUED && FGpuResourceManager::CanQueue(Desc))
		return m_ResourceManager->CreateTexture(Desc);

	F_ASSERT(Desc.Validate());
	return new FGpuTexture_OpenGL(this, Desc);
}

// ----------------------------------------------------------------
// Function:	CreateSampler
// Description:	N/A
// ----------------------------------------------------------------
FGpuSampler* FGpuContext_OpenGL::CreateSampler(const FGpuSamplerDesc& Desc)
{
	return new FGpuSampler_OpenGL(this, Desc);
}

// ----------------------------------------------------------------
// Function:	RealizeTexture
// Description:	Ensure the GL texture object exists
// ----------------------------------------------------------------
void FGpuContext_OpenGL::RealizeTexture(FGpuTexture_OpenGL* pTextureGL)
{
	pTextureGL->Realize();
}

// ----------------------------------------------------------------
// Function:	RealizeFramebuffer
// Description:	N/A
// ----------------------------------------------------------------
void FGpuContext_OpenGL::RealizeFramebuffer(FGpuFramebuffer* pFramebuffer)
{
	if (!pFramebuffer->GetNativeResource())
	{
		if (pFramebuffer->GetDepthAttachment())
			RealizeTexture(FGpuTexture_OpenGL::Get(pFramebuffer->GetDepthAttachment()));

		for (int i = pFramebuffer->GetNumColorAttachments(); i--;)
			RealizeTexture(FGpuTexture_OpenGL::Get(pFramebuffer->GetColorAttachment(i)));

		pFramebuffer->SetNativeResource(new FGpuFramebuffer_OpenGL(this, pFramebuffer));
	}
}

// ----------------------------------------------------------------
// Function:	PollCompletedSyncs
// Description:	Advance m_LastCompletedId for each signalled sync
// ----------------------------------------------------------------
void FGpuContext_OpenGL::PollCompletedSyncs()
{
	while (m_PendingSyncs.IsNonEmpty())
	{
		LPendingSync& rPending = m_PendingSyncs[0];

		GLint Status = 0;
		glGetSynciv(rPending.m_Sync, GL_SYNC_STATUS, sizeof(Status), nullptr, &Status);
		if (Status != GL_SIGNALED)
			break;

		glDeleteSync(rPending.m_Sync);
		m_LastCompletedId = rPending.m_SubmitId;
		m_PendingSyncs.RemoveAt(0);
	}
}

// ----------------------------------------------------------------
// Function:	GetResolvedSampler
// Description:	N/A
// ----------------------------------------------------------------
FGpuSampler_OpenGL* FGpuContext_OpenGL::GetResolvedSampler(const FGpuBaseAttrib* pAttrib, int iBinding)
{
	FGpuSampler* pSampler = pAttrib->m_pSamplers[iBinding];

	if (FGpuBaseAttrib::IsBuiltinSamplerEnum(pSampler))
		pSampler = GetBuiltinSampler(FGpuBaseAttrib::GetBuiltinSamplerEnum(pSampler));

	return static_cast<FGpuSampler_OpenGL*>(pSampler);
}
