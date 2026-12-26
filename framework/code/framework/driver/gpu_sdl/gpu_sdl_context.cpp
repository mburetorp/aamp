// ----------------------------------------------------------------
// File: gpu_sdl_context.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/base/cpu/numericlimits.h>
#include <framework/base/container/stringtools.h>
#include <framework/base/system/system.h>
#include <framework/driver/app_sdl/window_sdl.h>
#include <framework/graphics/gpu/gpu_attribute.h>
#include <framework/graphics/gpu/gpu_framebuffer.h>
#include <framework/graphics/gpu/gpu_pipelinerecord.h>
#include <framework/graphics/gpu/gpu_resourcemanager.h>
#include "gpu_sdl_config.h"
#include "gpu_sdl_context.h"
#include "gpu_sdl_buffer.h"
#include "gpu_sdl_fence.h"
#include "gpu_sdl_sampler.h"
#include "gpu_sdl_texture.h"
#include "gpu_sdl_transfer.h"

#ifdef F_WITH_SDL_SHADERCROSS
#include <SDL3_shadercross/SDL_shadercross.h>
#endif

F_CLASS_REGISTER_EX(FGpuContext_SDL, "SDLGpuDrv");

// ----------------------------------------------------------------
// Function:	GetStageBindingSlot
// Description:	Maps a global binding to the dense stage-local SDL slot
// ----------------------------------------------------------------
static uint32 GetStageBindingSlot(uint32 BindingMask, int iBinding)
{
	return FCpu::PopCount32(BindingMask & ((1u << iBinding) - 1u));
}

// ----------------------------------------------------------------
// Function:	FGpuContext_SDL
// Description:	N/A
// ----------------------------------------------------------------
FGpuContext_SDL::FGpuContext_SDL() = default;

// ----------------------------------------------------------------
// Function:	~FGpuContext_SDL
// Description:	N/A
// ----------------------------------------------------------------
FGpuContext_SDL::~FGpuContext_SDL() = default;

// ----------------------------------------------------------------
// Function:	Create
// Description:	N/A
// ----------------------------------------------------------------
bool FGpuContext_SDL::Create(FWindow* pWindow, const FGpuContextDesc& Info)
{
	F_ASSERT(m_ResourceManager == nullptr);
	m_ResourceManager.Reset(new FGpuResourceManager(this, F_SDL_RESOURCE_MANAGER_CONFIG));
#ifdef F_WITH_SDL_SHADERCROSS
	// Empty lets SDL pick the backend, shaders are cross compiled from SPIR-V whenever it is not Vulkan
	const FString DeviceName;
#else
	// Without shadercross only SPIR-V is available, which restricts SDL to the Vulkan backend
	const FString DeviceName = "vulkan";
#endif

	m_SwapchainDesc.m_Size = pWindow->GetDrawableSize();
	m_SwapchainDesc.m_SwapInterval = Info.m_SwapInterval;
	m_pSDLWindow =FSafeCast<FWindow_SDL>(pWindow)->GetSDLWindow();

#ifdef F_WITH_SDL_SHADERCROSS
	// Initialize SDL_shadercross if compiled in, required by non-Vulkan devices
	if (!SDL_ShaderCross_Init())
	{
		FLog::Error("[SDLGpuDrv] SDL_ShaderCross_Init failed: '%s'", SDL_GetError());
		return false;
	}
#endif

	// Determine shader formats to request based on backend and SDL_shadercross availability
	SDL_GPUShaderFormat ShaderFormats;
	if (DeviceName == "vulkan")
	{
		ShaderFormats = SDL_GPU_SHADERFORMAT_SPIRV;
	}
	else if (DeviceName.IsNonEmpty())
	{
#ifdef F_WITH_SDL_SHADERCROSS
		ShaderFormats = SDL_ShaderCross_GetSPIRVShaderFormats();
#else
		FLog::Error("[SDLGpuDrv] Backend '%s' requires SDL_shadercross (not compiled in)", DeviceName.GetPtr());
		return false;
#endif
	}
	else
	{
		ShaderFormats = SDL_GPU_SHADERFORMAT_SPIRV;
#ifdef F_WITH_SDL_SHADERCROSS
		ShaderFormats |= SDL_ShaderCross_GetSPIRVShaderFormats();
#endif
	}

	// Device properties
	const SDL_PropertiesID DeviceProperties = SDL_CreateProperties();
	SDL_SetBooleanProperty(DeviceProperties, SDL_PROP_GPU_DEVICE_CREATE_DEBUGMODE_BOOLEAN, Info.m_ValidationLevel > 0);
	SDL_SetBooleanProperty(DeviceProperties, SDL_PROP_GPU_DEVICE_CREATE_PREFERLOWPOWER_BOOLEAN, !Info.m_bFavorDiscreteGPU);
	SDL_SetBooleanProperty(DeviceProperties, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_PRIVATE_BOOLEAN, (ShaderFormats & SDL_GPU_SHADERFORMAT_PRIVATE) != 0);
	SDL_SetBooleanProperty(DeviceProperties, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_SPIRV_BOOLEAN, (ShaderFormats & SDL_GPU_SHADERFORMAT_SPIRV) != 0);
	SDL_SetBooleanProperty(DeviceProperties, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_DXBC_BOOLEAN, (ShaderFormats & SDL_GPU_SHADERFORMAT_DXBC) != 0);
	SDL_SetBooleanProperty(DeviceProperties, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_DXIL_BOOLEAN, (ShaderFormats & SDL_GPU_SHADERFORMAT_DXIL) != 0);
	SDL_SetBooleanProperty(DeviceProperties, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_MSL_BOOLEAN, (ShaderFormats & SDL_GPU_SHADERFORMAT_MSL) != 0);
	SDL_SetBooleanProperty(DeviceProperties, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_METALLIB_BOOLEAN, (ShaderFormats & SDL_GPU_SHADERFORMAT_METALLIB) != 0);

#ifdef SDL_PROP_GPU_DEVICE_CREATE_METAL_ALLOW_MACFAMILY1_BOOLEAN
	// Allow older Metal devices which cannot write to sRGB textures
	SDL_SetBooleanProperty(DeviceProperties, SDL_PROP_GPU_DEVICE_CREATE_METAL_ALLOW_MACFAMILY1_BOOLEAN, true);
#endif

	if (DeviceName.IsNonEmpty())
		SDL_SetStringProperty(DeviceProperties, SDL_PROP_GPU_DEVICE_CREATE_NAME_STRING, DeviceName.GetPtr());

	// Create SDL GPU device
	m_pSDLDevice = SDL_CreateGPUDeviceWithProperties(DeviceProperties);
	SDL_DestroyProperties(DeviceProperties);

	if (m_pSDLDevice == nullptr)
	{
		FLog::Error("[SDLGpuDrv] SDL_CreateGPUDevice failed with error message '%s'", SDL_GetError());
		return false;
	}

	// Claim window for use with SDL GPU
	if (!SDL_ClaimWindowForGPUDevice(m_pSDLDevice, m_pSDLWindow))
	{
		FLog::Error("[SDLGpuDrv] SDL_ClaimWindowForGPUDevice failed with error message '%s'", SDL_GetError());
		return false;
	}

	FLog::Info("[SDLGpuDrv] Using backend '%s'", SDL_GetGPUDeviceDriver(m_pSDLDevice));

	// Detect driver vendor
	DetectVendor();

	// Store API names
	m_Info.m_DisplayName.Format("SDL3 GPU (%s)", SDL_GetGPUDeviceDriver(m_pSDLDevice));
	m_Info.m_ShortName = "SDL";

	// Fill in capabilities
	m_Capabilities.m_AlignmentIndexBuffer = sizeof(uint32);
	m_Capabilities.m_bSupportsStorageBuffer = true;
	m_Capabilities.m_bSupportsComputeShader = true;
	m_Capabilities.m_bSupportsHardwarePCF = true;
	m_Capabilities.m_bSwapchainSRGB = SDL_WindowSupportsGPUSwapchainComposition(m_pSDLDevice, m_pSDLWindow, SDL_GPU_SWAPCHAINCOMPOSITION_SDR_LINEAR);

	// Fill in transforms
	m_Transforms.m_NativeClipSpaceTransform = mat4::ConstructIdentity();
	m_Transforms.m_NativeClipSpaceTransform.SetRow(2, vec4(0.0f, 0.0f, 0.5f, 0.5f));
	m_Transforms.m_ShadowBiasTransform = mat4::ConstructTranslation(vec3(0.5f, 0.5f, 0.5f));
	m_Transforms.m_ShadowBiasTransform.Scale(vec3(0.5f, -0.5f, 0.5f));

	// Create shader registry, pipeline cache and transfer manager
	m_ShaderRegistry.Reset(new FGpuShaderRegistry_SDL(this));
	m_PipelineCache.Create(m_pSDLDevice);
	m_ComputePipelineCache.Create(m_pSDLDevice);
	m_TransferManager.Reset(new FGpuTransferManager_SDL(m_pSDLDevice));

	ApplySwapchainDesc(true);

	return true;
}

// ----------------------------------------------------------------
// Function:	Destroy
// Description:	N/A
// ----------------------------------------------------------------
void FGpuContext_SDL::Destroy()
{
	WaitForGpuIdle();

	DestroyBuiltinSamplers();
	m_ResourceManager.Reset();

	// Destroy shader registry and caches
	m_PipelineCache.Destroy();
	m_ComputePipelineCache.Destroy();
	m_ShaderRegistry.Reset();

	// Destroy transfer manager
	m_TransferManager.Reset();

#ifdef F_WITH_SDL_SHADERCROSS
	// Quit SDL_shadercross
	SDL_ShaderCross_Quit();
#endif

	// Destroy SDL GPU device
	SDL_DestroyGPUDevice(m_pSDLDevice);

	m_pSDLDevice = nullptr;
	m_pSDLWindow = nullptr;
}

// ----------------------------------------------------------------
// Function:	StageShaderBinary
// Description:	N/A
// ----------------------------------------------------------------
void FGpuContext_SDL::StageShaderBinary(FGpuShaderBinary&& Binary)
{
	m_ShaderRegistry->StageShaderBinary(FMove(Binary));
}

// ----------------------------------------------------------------
// Function:	CommitShaderBinaries
// Description:	N/A
// ----------------------------------------------------------------
void FGpuContext_SDL::CommitShaderBinaries()
{
	Activate();

	if (m_ShaderRegistry->CommitStagedShaderBinaries())
	{
		// Pipelines hold the shaders that were replaced, so they have to be dropped and rebuilt
		m_PipelineCache.ClearPipelines();
		m_ComputePipelineCache.ClearPipelines();
	}
}

// ----------------------------------------------------------------
// Function:	Dispatch
// Description:	N/A
// ----------------------------------------------------------------
void FGpuContext_SDL::Dispatch(FGpuCommandBufferDesc& Buffer)
{
	F_UNUSED const auto InitialBeginRenderCount = m_BeginRenderCount;

	// Sort command buffer if requested
	SortCommandBuffer(Buffer);

	// Admit queued resources before acquiring the graphics command buffer so initial copies use their own submission
	m_ResourceManager->Process();

	// Acquire a graphics command buffer and flush dynamic uploads through copy passes on it
	SDL_GPUCommandBuffer* pSDLCommandBuffer = SDL_AcquireGPUCommandBuffer(m_pSDLDevice);
	static_cast<FGpuTransferManager_SDL&>(*m_TransferManager).FlushQueuedUploads(pSDLCommandBuffer);

	// Build render passes
	SDL_GPURenderPass* pSDLRenderPass = nullptr;
	uint64 Viewport = 0;
	m_bSwapchainAcquired = false;

	DispatchCommands(pSDLCommandBuffer, pSDLRenderPass, Viewport, Buffer.m_ppCommands, Buffer.m_nCommands);
	m_Stat.EndDispatch();

	// Submit, acquire fence and flush the delete queue for completed submissions
	SDL_GPUFence* pFence = SDL_SubmitGPUCommandBufferAndAcquireFence(pSDLCommandBuffer);
	m_PendingSubmissions.PushBack({ pFence, m_LastSubmittedId.fetch_add(1, std::memory_order_release) + 1 });

	if (Buffer.m_Flags & F_GPU_CMDBUFFERFLAG_SYNC_GPU)
		WaitForGpuIdle();

	F_ASSERT_MSG(m_BeginRenderCount == InitialBeginRenderCount, "Mismatching begin/end render commands");
}

// ----------------------------------------------------------------
// Function:	DispatchCommands
// Description:	N/A
// ----------------------------------------------------------------
void FGpuContext_SDL::DispatchCommands(SDL_GPUCommandBuffer* pSDLCommandBuffer, SDL_GPURenderPass*& pSDLRenderPass, uint64& Viewport, const FGpuCommand* const* ppCommands, int nCommands)
{
	for (int iCommand = 0; iCommand < nCommands; iCommand++)
	{
		const FGpuCommand* pCommand = ppCommands[iCommand];

		// Update viewport if necessary
		if (pSDLRenderPass && pCommand->m_Viewport && pCommand->m_Viewport != Viewport)
		{
			Viewport = pCommand->m_Viewport;
			SDL_GPUViewport SDLViewport{};
			SDLViewport.x = float32(pCommand->m_ViewportX);
			SDLViewport.y = float32(pCommand->m_ViewportY);
			SDLViewport.w = float32(pCommand->m_ViewportW);
			SDLViewport.h = float32(pCommand->m_ViewportH);
			SDLViewport.min_depth = 0.0f;
			SDLViewport.max_depth = 1.0f;
			SDL_SetGPUViewport(pSDLRenderPass, &SDLViewport);
		}

		switch (pCommand->m_Type)
		{
			case F_GPU_COMMAND_CHAIN:
			{
				const FGpuCommand_Chain* pCommandData = static_cast<const FGpuCommand_Chain*>(pCommand);
				DispatchCommands(pSDLCommandBuffer, pSDLRenderPass, Viewport, pCommandData->m_ppCommands, pCommandData->m_nCommands);
				break;
			}
			case F_GPU_COMMAND_BEGIN_RENDER:
			{
				const FGpuCommand_BeginRender* pCommandData = static_cast<const FGpuCommand_BeginRender*>(pCommand);
				const FGpuFramebuffer* pFramebuffer = pCommandData->m_pFramebuffer;
				const auto ClearFlags = pCommandData->m_ClearFlags;

				int nColorAttachments = 1;
				bool bHasDepthStencilAttachment = false;
				uint32 SwapchainWidth = 0;
				uint32 SwapchainHeight = 0;
				SDL_GPUColorTargetInfo aColorTargetInfo[F_GPU_MAX_COLOR_ATTACHMENTS]{};
				SDL_GPUDepthStencilTargetInfo DepthStencilTargetInfo{};

				// Color load op
				if (ClearFlags & F_GPU_CLEAR_COLOR)
				{
					aColorTargetInfo[0].clear_color.r = pCommandData->m_Color.GetRedF32();
					aColorTargetInfo[0].clear_color.g = pCommandData->m_Color.GetGreenF32();
					aColorTargetInfo[0].clear_color.b = pCommandData->m_Color.GetBlueF32();
					aColorTargetInfo[0].clear_color.a = pCommandData->m_Color.GetAlphaF32();
					aColorTargetInfo[0].load_op = SDL_GPU_LOADOP_CLEAR;
				}
				else if (ClearFlags & F_GPU_LOAD_COLOR)
				{
					aColorTargetInfo[0].load_op = SDL_GPU_LOADOP_LOAD;
				}
				else
				{
					aColorTargetInfo[0].load_op = SDL_GPU_LOADOP_DONT_CARE;
				}
				aColorTargetInfo[0].store_op = SDL_GPU_STOREOP_STORE;

				if (pFramebuffer)
				{
					bHasDepthStencilAttachment = pFramebuffer->GetDepthAttachment() != nullptr;
					nColorAttachments = pFramebuffer->GetNumColorAttachments();
					aColorTargetInfo[0].mip_level = pCommandData->m_ColorAttachmentMipLevel;
					aColorTargetInfo[0].layer_or_depth_plane = pCommandData->m_ColorAttachmentLayer;

					m_nActiveColorAttachments = nColorAttachments;

					// Resolve color attachment textures
					for (int i = 0; i < nColorAttachments; i++)
					{
						if (i > 0)
						{
							aColorTargetInfo[i].load_op = aColorTargetInfo[0].load_op;
							aColorTargetInfo[i].store_op = aColorTargetInfo[0].store_op;
							aColorTargetInfo[i].clear_color = aColorTargetInfo[0].clear_color;
							aColorTargetInfo[i].mip_level = aColorTargetInfo[0].mip_level;
							aColorTargetInfo[i].layer_or_depth_plane = aColorTargetInfo[0].layer_or_depth_plane;
						}

						FGpuTexture_SDL* pTextureSDL = static_cast<FGpuTexture_SDL*>(pFramebuffer->GetColorAttachment(i));
						aColorTargetInfo[i].texture = pTextureSDL ? pTextureSDL->GetSDLTexture() : nullptr;
						F_ASSERT(aColorTargetInfo[i].texture != nullptr);
						m_aActiveColorFormats[i] = pTextureSDL ? pTextureSDL->GetSDLFormat() : SDL_GPU_TEXTUREFORMAT_INVALID;
					}

					// Resolve depth attachment texture
					if (bHasDepthStencilAttachment)
					{
						FGpuTexture_SDL* pDepthTextureSDL = static_cast<FGpuTexture_SDL*>(pFramebuffer->GetDepthAttachment());
						DepthStencilTargetInfo.texture = pDepthTextureSDL ? pDepthTextureSDL->GetSDLTexture() : nullptr;
						F_ASSERT(DepthStencilTargetInfo.texture != nullptr);
						m_ActiveDepthFormat = pDepthTextureSDL ? pDepthTextureSDL->GetSDLFormat() : SDL_GPU_TEXTUREFORMAT_INVALID;
					}
					else
					{
						m_ActiveDepthFormat = SDL_GPU_TEXTUREFORMAT_INVALID;
					}
				}
				else
				{
					// Store new settings and apply them before the acquire, a change after this command buffer acquired waits for the next one
					if (pCommandData->m_pSwapchainDesc != nullptr && *pCommandData->m_pSwapchainDesc != m_SwapchainDesc)
					{
						m_bApplySwapchainDesc |= pCommandData->m_pSwapchainDesc->m_SwapInterval != m_SwapchainDesc.m_SwapInterval;
						m_SwapchainDesc = *pCommandData->m_pSwapchainDesc;
					}
					if (m_bApplySwapchainDesc && !m_bSwapchainAcquired)
					{
						ApplySwapchainDesc(false);
						m_bApplySwapchainDesc = false;
					}

					if (!SDL_WaitAndAcquireGPUSwapchainTexture(pSDLCommandBuffer, m_pSDLWindow, &aColorTargetInfo[0].texture, &SwapchainWidth, &SwapchainHeight))
						FLog::Error("[SDLGpuDrv] SDL_WaitAndAcquireGPUSwapchainTexture failed: %s", SDL_GetError());

					m_bSwapchainAcquired = true;
					m_aActiveColorFormats[0] = SDL_GetGPUSwapchainTextureFormat(m_pSDLDevice, m_pSDLWindow);
					m_nActiveColorAttachments = 1;
					m_ActiveDepthFormat = SDL_GPU_TEXTUREFORMAT_INVALID;
				}

				// Depth/stencil clear
				DepthStencilTargetInfo.load_op = SDL_GPU_LOADOP_DONT_CARE;
				DepthStencilTargetInfo.store_op = SDL_GPU_STOREOP_STORE;
				DepthStencilTargetInfo.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
				DepthStencilTargetInfo.stencil_store_op = SDL_GPU_STOREOP_STORE;

				if (ClearFlags & F_GPU_CLEAR_DEPTH)
				{
					DepthStencilTargetInfo.clear_depth = pCommandData->m_Depth;
					DepthStencilTargetInfo.load_op = SDL_GPU_LOADOP_CLEAR;
				}
				else if (ClearFlags & F_GPU_LOAD_DEPTH)
				{
					DepthStencilTargetInfo.load_op = SDL_GPU_LOADOP_LOAD;
				}
				if (ClearFlags & F_GPU_CLEAR_STENCIL)
				{
					DepthStencilTargetInfo.clear_stencil = pCommandData->m_Stencil;
					DepthStencilTargetInfo.stencil_load_op = SDL_GPU_LOADOP_CLEAR;
				}
				else if (ClearFlags & F_GPU_LOAD_STENCIL)
				{
					DepthStencilTargetInfo.stencil_load_op = SDL_GPU_LOADOP_LOAD;
				}

				m_BeginRenderCount++;
				Viewport = 0;

				// Swapchain may be unavailable under certain conditions
				if (nColorAttachments > 0 && aColorTargetInfo[0].texture == nullptr)
					break;

				// Begin render pass
				pSDLRenderPass = SDL_BeginGPURenderPass(pSDLCommandBuffer, aColorTargetInfo, nColorAttachments, bHasDepthStencilAttachment ? &DepthStencilTargetInfo : nullptr);

				// Set initial full viewport
				SDL_GPUViewport InitViewport{};
				InitViewport.x = 0.0f;
				InitViewport.y = 0.0f;
				InitViewport.w = float32(pFramebuffer ? pFramebuffer->GetWidth() : SwapchainWidth);
				InitViewport.h = float32(pFramebuffer ? pFramebuffer->GetHeight() : SwapchainHeight);
				InitViewport.min_depth = 0.0f;
				InitViewport.max_depth = 1.0f;
				SDL_SetGPUViewport(pSDLRenderPass, &InitViewport);
				break;
			}
			case F_GPU_COMMAND_RENDER_GEOMETRY:
			{
				if (m_BeginRenderCount <= 0)
					LogBeginEndRenderMismatch(ppCommands, nCommands, iCommand);

				if (pSDLRenderPass)
				{
					const FGpuCommand_Geometry* pCommandData = static_cast<const FGpuCommand_Geometry*>(pCommand);
					RenderGeometry(pSDLRenderPass, pSDLCommandBuffer, pCommandData);
				}
				break;
			}
			case F_GPU_COMMAND_END_RENDER:
			{
				if (m_BeginRenderCount <= 0)
					LogBeginEndRenderMismatch(ppCommands, nCommands, iCommand);

				if (pSDLRenderPass)
				{
					SDL_EndGPURenderPass(pSDLRenderPass);
					pSDLRenderPass = nullptr;
				}
				m_BeginRenderCount--;
				break;
			}
			case F_GPU_COMMAND_COPY_BUFFER:
			{
				F_ASSERT_MSG(pSDLRenderPass == nullptr, "COPY_BUFFER issued inside a render pass");

				const FGpuCommand_CopyBuffer* pCommandData = static_cast<const FGpuCommand_CopyBuffer*>(pCommand);

				size_t ResolvedBufferOffset = 0;
				FGpuBuffer_SDL* pBufferSDL = FGpuBuffer_SDL::Get(pCommandData->m_pGpuBuffer, ResolvedBufferOffset);
				FGpuTransferBuffer_SDL* pTransferBufferSDL = static_cast<FGpuTransferBuffer_SDL*>(pCommandData->m_pTransferBuffer);

				const uint32 Size = uint32(pCommandData->m_Size ? pCommandData->m_Size : pBufferSDL->GetSize());
				const uint32 GpuBufferOffset = uint32(pCommandData->m_GpuBufferOffset + ResolvedBufferOffset);

				// Begin copy pass
				SDL_GPUCopyPass* pCopyPass = SDL_BeginGPUCopyPass(pSDLCommandBuffer);

				if (pTransferBufferSDL->GetUsage() == FGpuTransferBufferUsage::UPLOAD)
				{
					// Upload
					const SDL_GPUTransferBufferLocation Src{ pTransferBufferSDL->GetSDLTransferBuffer(), uint32(pCommandData->m_TransferOffset) };
					const SDL_GPUBufferRegion Dst{ pBufferSDL->GetSDLBuffer(), GpuBufferOffset, Size };
					SDL_UploadToGPUBuffer(pCopyPass, &Src, &Dst, false);
				}
				else
				{
					// Download
					const SDL_GPUBufferRegion Src{ pBufferSDL->GetSDLBuffer(), GpuBufferOffset, Size};
					const SDL_GPUTransferBufferLocation Dst{ pTransferBufferSDL->GetSDLTransferBuffer(), uint32(pCommandData->m_TransferOffset) };
					SDL_DownloadFromGPUBuffer(pCopyPass, &Src, &Dst);
				}

				// End copy pass
				SDL_EndGPUCopyPass(pCopyPass);
				break;
			}
			case F_GPU_COMMAND_COPY_TEXTURE_TO_BUFFER:
			{
				F_ASSERT_MSG(pSDLRenderPass == nullptr, "COPY_TEXTURE_TO_BUFFER issued inside a render pass");

				const FGpuCommand_CopyTextureToBuffer* pCommandData = static_cast<const FGpuCommand_CopyTextureToBuffer*>(pCommand);
				FGpuTexture* pTexture = pCommandData->m_pTexture;
				if (pTexture == nullptr || !pTexture->IsResident() || pCommandData->m_MipLevel < 0 || pCommandData->m_MipLevel >= pTexture->GetNumMipLevels())
				{
					F_ASSERT_MSG(false, "COPY_TEXTURE_TO_BUFFER requires a resident texture and valid mip level");
					break;
				}

				const FGpuTexture_SDL* pTextureSDL = FGpuTexture_SDL::Get(pTexture);
				FGpuTransferBuffer_SDL* pTransferBufferSDL = static_cast<FGpuTransferBuffer_SDL*>(pCommandData->m_pTransferBuffer);

				const int Width = pTextureSDL->GetMipWidth(pCommandData->m_MipLevel);
				const int Height = pTextureSDL->GetMipHeight(pCommandData->m_MipLevel);

				const SDL_GPUTextureRegion Src{ pTextureSDL->GetSDLTexture(), uint32(pCommandData->m_MipLevel), uint32(pCommandData->m_Layer), 0, 0, 0, uint32(Width), uint32(Height), 1 };
				const SDL_GPUTextureTransferInfo Dst{ pTransferBufferSDL->GetSDLTransferBuffer(), 0, 0, 0 };

				SDL_GPUCopyPass* pCopyPass = SDL_BeginGPUCopyPass(pSDLCommandBuffer);
				SDL_DownloadFromGPUTexture(pCopyPass, &Src, &Dst);
				SDL_EndGPUCopyPass(pCopyPass);
				break;
			}
			case F_GPU_COMMAND_DISPATCH_COMPUTE:
			{
				F_ASSERT_MSG(pSDLRenderPass == nullptr, "DISPATCH_COMPUTE issued inside a render pass");

				const FGpuCommand_DispatchCompute* pCommandData = static_cast<const FGpuCommand_DispatchCompute*>(pCommand);
				const FGpuComputeAttrib* pComputeAttrib = pCommandData->m_pComputeAttrib;
				F_ASSERT(pComputeAttrib != nullptr);

				const FGpuComputeShader_SDL* pComputeShader = m_ShaderRegistry->GetComputeShader(pComputeAttrib->m_Shader.GetHash(), pComputeAttrib->m_ShaderCombination);
				if (pComputeShader == nullptr)
					break;

				SDL_GPUComputePipeline* pPipeline = m_ComputePipelineCache.GetOrCreate(pComputeAttrib->m_Shader.GetHash(), pComputeAttrib->m_ShaderCombination, *m_ShaderRegistry);
				if (pPipeline == nullptr)
					break;

				// Collect read-write storage buffer bindings
				SDL_GPUStorageBufferReadWriteBinding aBufferBindings[F_GPU_MAX_STORAGE_BINDINGS]{};
				uint32 nBufferBindings = 0;
				for (uint32 iBuffer = 0; iBuffer < pComputeShader->m_Reflection.m_nReadWriteStorageBuffers; iBuffer++)
				{
					FGpuBuffer* pBuffer = pComputeAttrib->m_pStorageBuffersRW[iBuffer];
					if (pBuffer == nullptr)
						continue;

					FGpuBuffer_SDL* pBufferSDL = FGpuBuffer_SDL::Get(pBuffer);
					aBufferBindings[nBufferBindings].buffer = pBufferSDL->GetSDLBuffer();
					aBufferBindings[nBufferBindings].cycle = false;
					nBufferBindings++;
				}

				// Collect read-write storage texture bindings
				SDL_GPUStorageTextureReadWriteBinding aTextureBindings[F_GPU_MAX_TEXTURE_BINDINGS]{};
				uint32 nTextureBindings = 0;
				for (uint32 iTexture = 0; iTexture < pComputeShader->m_Reflection.m_nReadWriteStorageTextures; iTexture++)
				{
					FGpuTexture_SDL* pTextureSDL = FGpuTexture_SDL::Get(pComputeAttrib->m_pStorageTexturesRW[iTexture]);
					if (pTextureSDL == nullptr)
						continue;

					aTextureBindings[nTextureBindings].texture = pTextureSDL->GetSDLTexture();
					aTextureBindings[nTextureBindings].mip_level = pComputeAttrib->m_aStorageTextureRWMipLevels[iTexture];
					aTextureBindings[nTextureBindings].layer = 0;
					aTextureBindings[nTextureBindings].cycle = false;
					nTextureBindings++;
				}

				// Begin compute pass
				SDL_GPUComputePass* pComputePass = SDL_BeginGPUComputePass(pSDLCommandBuffer,
					nTextureBindings > 0 ? aTextureBindings : nullptr,
					nTextureBindings,
					nBufferBindings > 0 ? aBufferBindings : nullptr,
					nBufferBindings
				);

				SDL_BindGPUComputePipeline(pComputePass, pPipeline);

				// Bind read-only storage buffers from attrib
				{
					SDL_GPUBuffer* aBuffers[F_GPU_MAX_STORAGE_BINDINGS]{};
					const uint32 nStorageSlots = pComputeShader->m_Reflection.m_nReadOnlyStorageBuffers;
					for (uint32 iBuffer = 0; iBuffer < nStorageSlots;)
					{
						while (iBuffer < nStorageSlots && pComputeAttrib->m_pStorageBuffers[iBuffer] == nullptr)
							iBuffer++;

						const uint32 FirstSlot = iBuffer;
						uint32 nBuffers = 0;
						while (iBuffer < nStorageSlots && pComputeAttrib->m_pStorageBuffers[iBuffer] != nullptr)
						{
							aBuffers[nBuffers] = FGpuBuffer_SDL::Get(pComputeAttrib->m_pStorageBuffers[iBuffer])->GetSDLBuffer();
							nBuffers++;
							iBuffer++;
						}

						if (nBuffers > 0)
							SDL_BindGPUComputeStorageBuffers(pComputePass, FirstSlot, aBuffers, nBuffers);
					}
				}

				// Bind sampled textures and samplers from attrib
				{
					const uint32 SamplerMask = pComputeShader->m_Reflection.m_SamplerMask;
					for (int iTexture = 0; iTexture < F_GPU_MAX_TEXTURE_BINDINGS; iTexture++)
					{
						if (!(SamplerMask & (1u << iTexture)))
							continue;

						FGpuTexture_SDL* pTextureSDL = FGpuTexture_SDL::Get(pComputeAttrib->m_pTextures[iTexture]);
						FGpuSampler_SDL* pSamplerSDL = GetResolvedSampler(pComputeAttrib, iTexture);
						if (pTextureSDL == nullptr || pSamplerSDL == nullptr)
							continue;

						SDL_GPUTextureSamplerBinding Binding{};
						Binding.texture = pTextureSDL->GetSDLTexture();
						Binding.sampler = pSamplerSDL->GetSDLSampler();
						SDL_BindGPUComputeSamplers(pComputePass, GetStageBindingSlot(SamplerMask, iTexture), &Binding, 1);
					}
				}

				// Push uniform data
				const uint32 ComputeMask = pComputeShader->m_Reflection.m_UniformBufferMask;
				for (int iConstantBuffer = 0; iConstantBuffer < F_GPU_MAX_CONSTANT_BINDINGS; iConstantBuffer++)
				{
					const FGpuShaderConstants& Constants = pComputeAttrib->m_ShaderConstants[iConstantBuffer];
					if (Constants.m_pData && (ComputeMask & (1u << iConstantBuffer)))
						SDL_PushGPUComputeUniformData(pSDLCommandBuffer, GetStageBindingSlot(ComputeMask, iConstantBuffer), Constants.m_pData, Constants.m_Size);
				}

				// Dispatch compute
				if (pCommandData->m_pIndirectBuffer)
				{
					// Dispatch with indirect args
					size_t IndirectBufferOffset = 0;
					FGpuBuffer_SDL* pIndirectBufferSDL = FGpuBuffer_SDL::Get(pCommandData->m_pIndirectBuffer, IndirectBufferOffset);
					const uint32 Offset = uint32(pCommandData->m_IndirectOffset + IndirectBufferOffset);
					SDL_DispatchGPUComputeIndirect(pComputePass, pIndirectBufferSDL->GetSDLBuffer(), Offset);
				}
				else
				{
					// Dispatch with directs args
					SDL_DispatchGPUCompute(pComputePass, pCommandData->m_GroupCountX, pCommandData->m_GroupCountY, pCommandData->m_GroupCountZ);
				}
				m_Stat.AddComputeDispatch();

				// End compute pass
				SDL_EndGPUComputePass(pComputePass);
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
}

// ----------------------------------------------------------------
// Function:	DispatchAndFence
// Description:	Dispatch command buffer and return a user-owned fence
// ----------------------------------------------------------------
FGpuFence* FGpuContext_SDL::DispatchAndFence(FGpuCommandBufferDesc& Buffer)
{
	Dispatch(Buffer);

	// Last submission fence is returned to the user, so remove it from internal tracking
	F_ASSERT(m_PendingSubmissions.IsNonEmpty());
	const LPendingSubmission Last = m_PendingSubmissions.PopBack();

	return new FGpuFence_SDL(m_pSDLDevice, Last.m_pFence);
}

// ----------------------------------------------------------------
// Function:	WaitForGpuIdle
// Description:	Wait for all pending GPU work to complete
// ----------------------------------------------------------------
void FGpuContext_SDL::WaitForGpuIdle()
{
	SDL_WaitForGPUIdle(m_pSDLDevice);

	// All submissions are now complete
	for (LPendingSubmission& rPending : m_PendingSubmissions)
	{
		SDL_ReleaseGPUFence(m_pSDLDevice, rPending.m_pFence);
		m_LastCompletedId = rPending.m_SubmitId;
	}
	m_PendingSubmissions.Clear();
}

// ----------------------------------------------------------------
// Function:	CreateBuffer
// Description:	N/A
// ----------------------------------------------------------------
FGpuBuffer* FGpuContext_SDL::CreateBuffer(const FGpuBufferDesc& Desc)
{
	if (Desc.m_CreateMode == FGpuResourceCreateMode::QUEUED && FGpuResourceManager::CanQueue(Desc))
		return m_ResourceManager->CreateBuffer(Desc);

	FGpuBuffer_SDL* pBuffer = new FGpuBuffer_SDL(this, Desc);

	if (Desc.m_pData)
		GetTransferManager()->UploadBufferData(pBuffer, Desc.m_pData, Desc.m_Size, 0, false);

	if (Desc.m_bFreeData && Desc.m_pData)
		delete[] static_cast<const uint8*>(Desc.m_pData);

	return pBuffer;
}

// ----------------------------------------------------------------
// Function:	CreateTransferBuffer
// Description:	N/A
// ----------------------------------------------------------------
FGpuTransferBuffer* FGpuContext_SDL::CreateTransferBuffer(const FGpuTransferBufferDesc& Desc)
{
	return new FGpuTransferBuffer_SDL(this, Desc);
}

// ----------------------------------------------------------------
// Function:	CreateTexture
// Description:	N/A
// ----------------------------------------------------------------
FGpuTexture* FGpuContext_SDL::CreateTexture(const FGpuTextureDesc& Desc)
{
	if (Desc.m_CreateMode == FGpuResourceCreateMode::QUEUED && FGpuResourceManager::CanQueue(Desc))
		return m_ResourceManager->CreateTexture(Desc);

	F_ASSERT(Desc.Validate());
	FGpuTexture_SDL* pTexture = new FGpuTexture_SDL(this, Desc);

	if (Desc.m_bFreeData)
	{
		for (int i = 0; i < F_GPU_MAX_MIP_LEVELS; i++)
			delete[] static_cast<uint8*>(const_cast<void*>(Desc.m_aData[i]));
	}

	if (!pTexture->IsValid())
	{
		delete pTexture;
		return nullptr;
	}

	if (pTexture->HasPendingUploads())
		static_cast<FGpuTransferManager_SDL&>(*m_TransferManager).RegisterPendingTexture(pTexture);

	return pTexture;
}

// ----------------------------------------------------------------
// Function:	CreateSampler
// Description:	N/A
// ----------------------------------------------------------------
FGpuSampler* FGpuContext_SDL::CreateSampler(const FGpuSamplerDesc& Desc)
{
	return new FGpuSampler_SDL(this, Desc);
}

// ----------------------------------------------------------------
// Function:	ApplySwapchainDesc
// Description:	Apply the stored swapchain settings, only Create may give up the sRGB composition
// ----------------------------------------------------------------
void FGpuContext_SDL::ApplySwapchainDesc(bool bCreate)
{
	SDL_GPUPresentMode PresentMode = SDL_GPU_PRESENTMODE_VSYNC;
	switch (m_SwapchainDesc.m_SwapInterval)
	{
		case FGpuSwapInterval::VSYNC:
			PresentMode = SDL_GPU_PRESENTMODE_VSYNC;
			break;
		case FGpuSwapInterval::IMMEDIATE:
			PresentMode = SDL_GPU_PRESENTMODE_IMMEDIATE;
			break;
		case FGpuSwapInterval::MAILBOX:
			PresentMode = SDL_GPU_PRESENTMODE_MAILBOX;
			break;
		default:
			F_ASSERT_MSG(false, "Invalid swap interval");
			break;
	}

	// Fall back to VSYNC if the requested mode is not supported
	if (PresentMode != SDL_GPU_PRESENTMODE_VSYNC && !SDL_WindowSupportsGPUPresentMode(m_pSDLDevice, m_pSDLWindow, PresentMode))
	{
		FLog::Warning("[SDLGpuDrv] Requested present mode not supported, falling back to VSYNC");
		PresentMode = SDL_GPU_PRESENTMODE_VSYNC;
	}

	const SDL_GPUSwapchainComposition Composition = m_Capabilities.m_bSwapchainSRGB ? SDL_GPU_SWAPCHAINCOMPOSITION_SDR_LINEAR : SDL_GPU_SWAPCHAINCOMPOSITION_SDR;
	if (!SDL_SetGPUSwapchainParameters(m_pSDLDevice, m_pSDLWindow, Composition, PresentMode))
	{
		FLog::Warning("[SDLGpuDrv] SDL_SetGPUSwapchainParameters failed: %s", SDL_GetError());

		// Capabilities are read by the app, so they only change before the context is in use
		if (bCreate && m_Capabilities.m_bSwapchainSRGB)
		{
			m_Capabilities.m_bSwapchainSRGB = false;
			SDL_SetGPUSwapchainParameters(m_pSDLDevice, m_pSDLWindow, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, PresentMode);
		}
	}
}

// ----------------------------------------------------------------
// Function:	Delete
// Description:	N/A
// ----------------------------------------------------------------
void FGpuContext_SDL::Delete(FGpuResource* pResource)
{
	if (!F_VERIFY_MSG(m_ResourceManager != nullptr, "GPU resource released after context destruction"))
		return;

	m_ResourceManager->EnqueueDelete(pResource, GetLastSubmittedId() + 1 + F_SDL_FRAMES_IN_FLIGHT);
}

// ----------------------------------------------------------------
// Function:	FlushDeleteQueue
// Description:	N/A
// ----------------------------------------------------------------
void FGpuContext_SDL::FlushDeleteQueue()
{
	PollCompletedSubmissions();
	m_ResourceManager->FlushDeleteQueue(GetLastCompletedId(), F_SDL_RESOURCE_DELETE_CONFIG);
}

// ----------------------------------------------------------------
// Function:	RenderGeometry
// Description:	N/A
// ----------------------------------------------------------------
void FGpuContext_SDL::RenderGeometry(SDL_GPURenderPass* pRenderPass, SDL_GPUCommandBuffer* pCommandBuffer, const FGpuCommand_Geometry* pCommand)
{
	// Skip the draw while the geometry buffers are still queued for creation
	if (!pCommand->m_pGeometry->IsResident())
		return;

	const FGpuGeometry* pGeometry = pCommand->m_pGeometry;
	const FGpuGraphicsAttrib* pAttrib = pCommand->m_pGraphicsAttrib;

	// Get shader
	const FGpuShader_SDL* pShader = m_ShaderRegistry->GetShader(pAttrib->m_Shader.GetHash(), pAttrib->m_ShaderCombination);
	if (pShader == nullptr)
	{
		FLog::Warning("[SDLGpuDrv] Shader not found (name='%s', combination=%u)", pAttrib->m_Shader.GetDebugString(), pAttrib->m_ShaderCombination);
		return;
	}

	// Get or create pipeline
	SDL_GPUGraphicsPipeline* pPipeline = m_PipelineCache.GetOrCreate(pAttrib, pGeometry, pShader, m_aActiveColorFormats, m_nActiveColorAttachments, m_ActiveDepthFormat);
	if (pPipeline == nullptr)
		return;

	// Record pipeline if recording is active
	if (m_PipelineRecording.m_bRecording)
	{
		int aColorFormats[F_GPU_MAX_COLOR_ATTACHMENTS]{};
		for (int i = 0; i < m_nActiveColorAttachments; i++)
			aColorFormats[i] = int(m_aActiveColorFormats[i]);
		const FGpuPipelineDesc Desc(*pAttrib, *pGeometry, aColorFormats, m_nActiveColorAttachments, int(m_ActiveDepthFormat));
		m_PipelineRecording.m_Pipelines.Insert(FGpuPipelineKey(Desc), Desc);
	}

	// Bind pipeline
	SDL_BindGPUGraphicsPipeline(pRenderPass, pPipeline);

	// Apply stencil reference (dynamic state, not part of the pipeline object)
	if (pAttrib->m_bStencil)
		SDL_SetGPUStencilReference(pRenderPass, uint8((pAttrib->m_StencilTestFront >> 4) & 0xFF));

	// Apply scissor rectangle if set
	if (pAttrib->m_ScissorRect != 0)
	{
		const int MinX = int(pAttrib->m_ScissorRect) & 0x3FFF;
		const int MinY = int(pAttrib->m_ScissorRect >> 14) & 0x3FFF;
		const int MaxX = int(pAttrib->m_ScissorRect >> 28) & 0x3FFF;
		const int MaxY = int(pAttrib->m_ScissorRect >> 42) & 0x3FFF;
		const SDL_Rect ScissorRect{ MinX, MinY, MaxX - MinX, MaxY - MinY };
		SDL_SetGPUScissor(pRenderPass, &ScissorRect);
	}

	// Bind vertex buffer
	size_t VertexBufferOffset = 0;
	FGpuBuffer_SDL* pVertexBufferSDL = FGpuBuffer_SDL::Get(pGeometry->GetVertexBuffer(), VertexBufferOffset);
	const SDL_GPUBufferBinding VBBinding{ pVertexBufferSDL->GetSDLBuffer(), uint32(VertexBufferOffset) };
	SDL_BindGPUVertexBuffers(pRenderPass, 0, &VBBinding, 1);

	// Bind index buffer if present
	if (pGeometry->GetIndexBuffer())
	{
		size_t IndexBufferOffset = 0;
		FGpuBuffer_SDL* pIndexBufferSDL = FGpuBuffer_SDL::Get(pGeometry->GetIndexBuffer(), IndexBufferOffset);
		const SDL_GPUBufferBinding IBBinding{ pIndexBufferSDL->GetSDLBuffer(), uint32(IndexBufferOffset) };
		const SDL_GPUIndexElementSize IndexSize = pGeometry->GetIndexType() == F_GPU_DATATYPE_UINT32 ? SDL_GPU_INDEXELEMENTSIZE_32BIT : SDL_GPU_INDEXELEMENTSIZE_16BIT;
		SDL_BindGPUIndexBuffer(pRenderPass, &IBBinding, IndexSize);
	}

	// Push shader constants
	const uint32 VertexMask = pShader->m_aUniformBufferMask[int(FGpuShaderStage::VERTEX)];
	const uint32 FragmentMask = pShader->m_aUniformBufferMask[int(FGpuShaderStage::FRAGMENT)];
	for (int i = 0; i < F_GPU_MAX_CONSTANT_BINDINGS; i++)
	{
		const FGpuShaderConstants& Constants = pAttrib->m_ShaderConstants[i];
		if (!Constants.m_pData)
			continue;

		if (VertexMask & (1u << i))
			SDL_PushGPUVertexUniformData(pCommandBuffer, GetStageBindingSlot(VertexMask, i), Constants.m_pData, Constants.m_Size);
		if (FragmentMask & (1u << i))
			SDL_PushGPUFragmentUniformData(pCommandBuffer, GetStageBindingSlot(FragmentMask, i), Constants.m_pData, Constants.m_Size);
	}

	// Bind textures
	{
		for (int iStage = int(FGpuShaderStage::VERTEX); iStage <= int(FGpuShaderStage::FRAGMENT); iStage++)
		{
			const uint32 SamplerMask = pShader->m_aSamplerMask[iStage];
			for (int iTexture = 0; iTexture < F_GPU_MAX_TEXTURE_BINDINGS; iTexture++)
			{
				if (!(SamplerMask & (1u << iTexture)))
					continue;

				FGpuTexture_SDL* pTextureSDL = FGpuTexture_SDL::Get(pAttrib->m_pTextures[iTexture]);
				FGpuSampler_SDL* pSamplerSDL = GetResolvedSampler(pAttrib, iTexture);
				if (pTextureSDL == nullptr || pSamplerSDL == nullptr)
					continue;

				SDL_GPUTextureSamplerBinding Binding{};
				Binding.texture = pTextureSDL->GetSDLTexture();
				Binding.sampler = pSamplerSDL->GetSDLSampler();
				if (iStage == int(FGpuShaderStage::VERTEX))
					SDL_BindGPUVertexSamplers(pRenderPass, GetStageBindingSlot(SamplerMask, iTexture), &Binding, 1);
				else
					SDL_BindGPUFragmentSamplers(pRenderPass, GetStageBindingSlot(SamplerMask, iTexture), &Binding, 1);
			}
		}
	}

	// Bind storage buffers, per stage so a stage that declares none is left untouched
	{
		SDL_GPUBuffer* aBuffers[F_GPU_MAX_STORAGE_BINDINGS]{};

		for (int iStage = int(FGpuShaderStage::VERTEX); iStage <= int(FGpuShaderStage::FRAGMENT); iStage++)
		{
			const uint32 nStorageSlots = pShader->m_aReadOnlyStorageBufferCount[iStage];
			for (uint32 iBuffer = 0; iBuffer < nStorageSlots;)
			{
				while (iBuffer < nStorageSlots && pAttrib->m_pStorageBuffers[iBuffer] == nullptr)
					iBuffer++;

				// Bound as contiguous runs at their real slots, so a gap does not shift the ones after it
				const uint32 FirstSlot = iBuffer;
				uint32 nBuffers = 0;
				while (iBuffer < nStorageSlots && pAttrib->m_pStorageBuffers[iBuffer] != nullptr)
				{
					aBuffers[nBuffers] = FGpuBuffer_SDL::Get(pAttrib->m_pStorageBuffers[iBuffer])->GetSDLBuffer();
					nBuffers++;
					iBuffer++;
				}

				if (nBuffers > 0)
				{
					if (iStage == int(FGpuShaderStage::VERTEX))
						SDL_BindGPUVertexStorageBuffers(pRenderPass, FirstSlot, aBuffers, nBuffers);
					else
						SDL_BindGPUFragmentStorageBuffers(pRenderPass, FirstSlot, aBuffers, nBuffers);
				}
			}
		}
	}

	// Draw
	if (pCommand->m_pIndirectBuffer)
	{
		// Indirect
		size_t IndirectBufferOffset = 0;
		FGpuBuffer_SDL* pIndirectBufferSDL = FGpuBuffer_SDL::Get(pCommand->m_pIndirectBuffer, IndirectBufferOffset);
		const uint32 Offset = uint32(pCommand->m_IndirectOffset + IndirectBufferOffset);

		if (pGeometry->GetIndexBuffer())
			SDL_DrawGPUIndexedPrimitivesIndirect(pRenderPass, pIndirectBufferSDL->GetSDLBuffer(), Offset, pCommand->m_nDrawCount);
		else
			SDL_DrawGPUPrimitivesIndirect(pRenderPass, pIndirectBufferSDL->GetSDLBuffer(), Offset, pCommand->m_nDrawCount);
	}
	else if (pGeometry->GetIndexBuffer())
	{
		// Indexed
		SDL_DrawGPUIndexedPrimitives(pRenderPass, pGeometry->GetCount(), pCommand->m_nInstances, pGeometry->GetFirst(), 0, pCommand->m_iFirstInstance);
	}
	else
	{
		// Non-indexed
		SDL_DrawGPUPrimitives(pRenderPass, pGeometry->GetCount(), pCommand->m_nInstances, pGeometry->GetFirst(), pCommand->m_iFirstInstance);
	}

	m_Stat.AddGeometryCommand();
}

// ----------------------------------------------------------------
// Function:	StartPipelineRecord
// Description:	Deliberately keeps whatever ReplayPipelines left behind, so the record is the union of both
// ----------------------------------------------------------------
void FGpuContext_SDL::StartPipelineRecord()
{
	m_PipelineRecording.m_bRecording = true;
}

// ----------------------------------------------------------------
// Function:	StopPipelineRecord
// Description:	N/A
// ----------------------------------------------------------------
FGpuPipelineRecord FGpuContext_SDL::StopPipelineRecord()
{
	m_PipelineRecording.m_bRecording = false;

	if (m_PipelineRecording.m_Pipelines.GetNum() == 0)
		return FGpuPipelineRecord(this);

	FArray<FGpuPipelineDesc> Descs;
	Descs.Reserve(m_PipelineRecording.m_Pipelines.GetNum());
	for (auto It = m_PipelineRecording.m_Pipelines.GetIterator(); It.IsValid(); ++It)
		Descs.PushBack(*It);

	return FGpuPipelineRecord(this, FMove(Descs));
}

// ----------------------------------------------------------------
// Function:	ReplayPipelines
// Description:	N/A
// ----------------------------------------------------------------
void FGpuContext_SDL::ReplayPipelines(const FGpuPipelineRecord& Record)
{
	// SDL manages the pipeline cache internally, so there is no persisted payload to import
	const FArray<FGpuPipelineDesc>& Descs = Record.GetRecordedGraphicsDescs();

	int nBuilt = 0;
	for (const FGpuPipelineDesc& Desc : Descs)
	{
		const FGpuShader_SDL* pShader = m_ShaderRegistry->GetShader(Desc.m_Shader.GetHash(), Desc.m_ShaderCombination);
		if (pShader == nullptr)
			continue;

		if (m_PipelineCache.GetOrCreate(Desc, pShader) != nullptr)
			nBuilt++;

		m_PipelineRecording.m_Pipelines.Insert(FGpuPipelineKey(Desc), Desc);
	}

	FLog::Info("[SDLGpuDrv] Built %d of %d recorded pipelines", nBuilt, Descs.GetNum());

}

// ----------------------------------------------------------------
// Function:	PollCompletedSubmissions
// Description:	Advance m_LastCompletedId for each signalled fence
// ----------------------------------------------------------------
void FGpuContext_SDL::PollCompletedSubmissions()
{
	while (m_PendingSubmissions.IsNonEmpty())
	{
		LPendingSubmission& rPending = m_PendingSubmissions[0];
		if (!SDL_QueryGPUFence(m_pSDLDevice, rPending.m_pFence))
			break;

		SDL_ReleaseGPUFence(m_pSDLDevice, rPending.m_pFence);

		m_LastCompletedId = rPending.m_SubmitId;
		m_PendingSubmissions.RemoveAt(0);
	}
}

// ----------------------------------------------------------------
// Function:	GetResolvedSampler
// Description:	N/A
// ----------------------------------------------------------------
FGpuSampler_SDL* FGpuContext_SDL::GetResolvedSampler(const FGpuBaseAttrib* pAttrib, int iBinding)
{
	FGpuSampler* pSampler = pAttrib->m_pSamplers[iBinding];

	if (FGpuBaseAttrib::IsBuiltinSamplerEnum(pSampler))
		pSampler = GetBuiltinSampler(FGpuBaseAttrib::GetBuiltinSamplerEnum(pSampler));

	return static_cast<FGpuSampler_SDL*>(pSampler);
}

// ----------------------------------------------------------------
// Function:	DetectVendor
// Description:	N/A
// ----------------------------------------------------------------
void FGpuContext_SDL::DetectVendor()
{
#if SDL_VERSION_ATLEAST(3, 4, 0)
	const SDL_PropertiesID Props = SDL_GetGPUDeviceProperties(m_pSDLDevice);
	const char* pDeviceName = SDL_GetStringProperty(Props, SDL_PROP_GPU_DEVICE_NAME_STRING, "unknown");
	const char* pDriverName = SDL_GetStringProperty(Props, SDL_PROP_GPU_DEVICE_DRIVER_NAME_STRING, "unknown");
#else
	const char* pDeviceName = "unknown";
	const char* pDriverName = SDL_GetGPUDeviceDriver(m_pSDLDevice);
#endif

	m_Info.m_DeviceName = pDeviceName;

	if (FStringTools::Find(pDeviceName, "NVIDIA") != -1)
		m_Info.m_Vendor = F_GPU_VENDOR_NVIDIA;
	else if (FStringTools::Find(pDeviceName, "AMD") != -1 || FStringTools::Find(pDeviceName, "ATI") != -1 || FStringTools::Find(pDeviceName, "Radeon") != -1)
		m_Info.m_Vendor = F_GPU_VENDOR_AMD;
	else if (FStringTools::Find(pDeviceName, "Intel") != -1 || FStringTools::Find(pDriverName, "Intel") != -1)
		m_Info.m_Vendor = F_GPU_VENDOR_INTEL;
	else
		m_Info.m_Vendor = F_GPU_VENDOR_UNKNOWN;

	FLog::Info("[SDLGpuDrv] Device: %s", pDeviceName);
	FLog::Info("[SDLGpuDrv] Driver: %s", pDriverName);
}
