#include <atomic>
#include <framework/base/base.h>
#include <framework/base/log/log.h>
#include <framework/base/random/random.h>
#include <framework/base/container/flatmap.h>
#include <framework/base/container/path.h>
#include <framework/base/container/string.h>
#include <framework/base/concurrency/threadpool.h>
#include <framework/base/math/math.h>
#include <framework/base/math/mat4.h>
#include <framework/base/math/vec2.h>
#include <framework/base/math/vec3.h>
#include <framework/base/math/vectormath.h>
#include <framework/base/cpu/cpu.h>
#include <framework/base/system/system.h>
#include <framework/base/io/virtualfilesystem.h>
#include <framework/app/application.h>
#include <framework/app/window.h>
#include <framework/graphics/gpu/gpu_attribute.h>
#include <framework/graphics/gpu/gpu_buffer.h>
#include <framework/graphics/gpu/gpu_context.h>
#include <framework/graphics/gpu/gpu_command.h>
#include <framework/graphics/gpu/gpu_geometry.h>
#include <framework/graphics/gpu/gpu_resourcemanager.h>
#include <framework/graphics/gpu/gpu_sampler.h>
#include <framework/graphics/gpu/gpu_texture.h>
#include <framework/graphics/gpu/gpu_thread.h>
#include <framework/graphics/gputools/gpu_shadercompiler.h>
#include <framework/graphics/text/font.h>
#include <framework/graphics/renderer/canvas.h>
#include <framework/graphics/renderer/rendercontext.h>
#include <framework/graphics/gpu/gpu_framebuffer.h>
#include <framework/graphics/renderer/renderutil.h>

F_CLASS_LINK(FGpuContext_Stub);

#if F_WITH_GPUDRV_SDL
	F_CLASS_LINK(FGpuContext_SDL);
#endif
#if F_WITH_GPUDRV_OPENGL
	F_CLASS_LINK(FGpuContext_OpenGL3_SDL);
	F_CLASS_LINK(FGpuContext_OpenGL4_SDL);
#endif
#if F_WITH_GPUDRV_VULKAN
	F_CLASS_LINK(FGpuContext_Vulkan);
#endif

// Command-line switches
static constexpr FCommandLineSwitchDef TESTBED_SWITCH_STRESS_CREATE = { 0, "stress-create", "Run the CreateXxx multi-thread concurrency stress test then exit", 0 };
static constexpr FCommandLineSwitchDef TESTBED_SWITCH_COMPUTE_TEST = { 0, "compute-test", "Run compute and indirect rendering validation then exit", 0 };

// ----------------------------------------------------------------
// Cube mesh data
// ----------------------------------------------------------------

struct FCubeVertex
{
	vec3 Position;
	vec3 Normal;
	vec2 TexCoord;
};

static constexpr FCubeVertex CUBE_VERTICES[24] =
{
	// Front face (+Z)
	{ vec3(-0.5f, -0.5f,  0.5f), vec3( 0,  0,  1), vec2(0, 0) },
	{ vec3( 0.5f, -0.5f,  0.5f), vec3( 0,  0,  1), vec2(1, 0) },
	{ vec3( 0.5f,  0.5f,  0.5f), vec3( 0,  0,  1), vec2(1, 1) },
	{ vec3(-0.5f,  0.5f,  0.5f), vec3( 0,  0,  1), vec2(0, 1) },
	// Back face (-Z)
	{ vec3( 0.5f, -0.5f, -0.5f), vec3( 0,  0, -1), vec2(0, 0) },
	{ vec3(-0.5f, -0.5f, -0.5f), vec3( 0,  0, -1), vec2(1, 0) },
	{ vec3(-0.5f,  0.5f, -0.5f), vec3( 0,  0, -1), vec2(1, 1) },
	{ vec3( 0.5f,  0.5f, -0.5f), vec3( 0,  0, -1), vec2(0, 1) },
	// Right face (+X)
	{ vec3( 0.5f, -0.5f,  0.5f), vec3( 1,  0,  0), vec2(0, 0) },
	{ vec3( 0.5f, -0.5f, -0.5f), vec3( 1,  0,  0), vec2(1, 0) },
	{ vec3( 0.5f,  0.5f, -0.5f), vec3( 1,  0,  0), vec2(1, 1) },
	{ vec3( 0.5f,  0.5f,  0.5f), vec3( 1,  0,  0), vec2(0, 1) },
	// Left face (-X)
	{ vec3(-0.5f, -0.5f, -0.5f), vec3(-1,  0,  0), vec2(0, 0) },
	{ vec3(-0.5f, -0.5f,  0.5f), vec3(-1,  0,  0), vec2(1, 0) },
	{ vec3(-0.5f,  0.5f,  0.5f), vec3(-1,  0,  0), vec2(1, 1) },
	{ vec3(-0.5f,  0.5f, -0.5f), vec3(-1,  0,  0), vec2(0, 1) },
	// Top face (+Y)
	{ vec3(-0.5f,  0.5f,  0.5f), vec3( 0,  1,  0), vec2(0, 0) },
	{ vec3( 0.5f,  0.5f,  0.5f), vec3( 0,  1,  0), vec2(1, 0) },
	{ vec3( 0.5f,  0.5f, -0.5f), vec3( 0,  1,  0), vec2(1, 1) },
	{ vec3(-0.5f,  0.5f, -0.5f), vec3( 0,  1,  0), vec2(0, 1) },
	// Bottom face (-Y)
	{ vec3(-0.5f, -0.5f, -0.5f), vec3( 0, -1,  0), vec2(0, 0) },
	{ vec3( 0.5f, -0.5f, -0.5f), vec3( 0, -1,  0), vec2(1, 0) },
	{ vec3( 0.5f, -0.5f,  0.5f), vec3( 0, -1,  0), vec2(1, 1) },
	{ vec3(-0.5f, -0.5f,  0.5f), vec3( 0, -1,  0), vec2(0, 1) },
};

static constexpr uint16 CUBE_INDICES[36] =
{
	 0,  1,  2,  0,  2,  3,
	 4,  5,  6,  4,  6,  7,
	 8,  9, 10,  8, 10, 11,
	12, 13, 14, 12, 14, 15,
	16, 17, 18, 16, 18, 19,
	20, 21, 22, 20, 22, 23,
};

// ----------------------------------------------------------------
// Class:		FTestApplication
// Description:	N/A
// ----------------------------------------------------------------
class FTestApplication : public FApplication, public FWindowCallbacks
{
	F_CLASS_DECLARE(FTestApplication, FApplication);

	struct LConstants
	{
		mat4 m_ViewProjectionTransform;
		mat4 m_ModelTransform;
		vec4 m_LightDir;
	};

	struct LWindowInstance
	{
		LWindowInstance() = default;
		~LWindowInstance()
		{
			m_InstanceDataBuffer.Reset();
			m_ComputeTexture.Reset();
			m_IndirectDispatchBuffer.Reset();
			m_IndirectBuffer.Reset();
			m_DummyVB.Reset();
			m_SceneFramebuffer.Reset();
			m_CubemapTexture.Reset();
			m_BrickTexture.Reset();
			m_PlasmaTexture.Reset();
			m_RenderUtil.Reset();
			m_RenderContext.Reset();
			m_Canvas.Reset();

			// Destroy the context after the resources released through it and before the window it renders to
			FGpuContext* pGpuContext = m_Window != nullptr ? m_Window->GetGpuContext() : nullptr;
			if (pGpuContext != nullptr)
			{
				pGpuContext->Destroy();
				delete pGpuContext;
			}
		}

		FSharedPtr<FWindow> m_Window;
		FUniquePtr<FCanvas> m_Canvas;
		FUniquePtr<FRenderContext> m_RenderContext;
		FUniquePtr<FRenderUtil> m_RenderUtil;
		FUniquePtr<FGpuTexture> m_BrickTexture;
		FUniquePtr<FGpuTexture> m_PlasmaTexture;
		FUniquePtr<FGpuTexture> m_CubemapTexture;
		FUniquePtr<FGpuFramebuffer> m_SceneFramebuffer;
		FUniquePtr<FGpuTexture> m_ComputeTexture;
		FUniquePtr<FGpuBuffer> m_IndirectDispatchBuffer;
		FUniquePtr<FGpuBuffer> m_IndirectBuffer;
		FUniquePtr<FGpuBuffer> m_DummyVB;
		FUniquePtr<FGpuBuffer> m_InstanceDataBuffer;
	};

	// Holds the resources produced by the multi-thread create stress test so they stay alive
	// until the queued uploads have been flushed on the GPU dispatch thread
	struct LStressResourceSet
	{
		FUniquePtr<FGpuTexture> m_InFlightTexture;
		FUniquePtr<FGpuBuffer> m_InFlightBuffer;
		FUniquePtr<FGpuTexture> m_VolumeTexture;
		FUniquePtr<FGpuTexture> m_FloatTexture;
		FArray<FUniquePtr<FGpuTexture>> m_Textures;
		FArray<FUniquePtr<FGpuTexture>> m_ArrayTextures;
		FArray<FUniquePtr<FGpuTexture>> m_CubeTextures;
		FArray<FUniquePtr<FGpuBuffer>> m_Buffers;
		FArray<FUniquePtr<FGpuSampler>> m_Samplers;
		FArray<FUniquePtr<FGpuTransferBuffer>> m_TransferBuffers;
	};

	enum class LStressPhase
	{
		TEXTURE_IN_FLIGHT,
		BUFFER_IN_FLIGHT,
		WAIT_RESIDENT,
		DRAIN_PUBLISHED,
	};

	// Counts error-level log messages during the stress run so a failed backend create is caught even
	// when the returned wrapper is non-null (every create-failure path logs an error and the Vulkan
	// validation layer routes its errors here too)
	class LErrorCountingLogger : public FLogger
	{
	public:
		virtual bool OnError(const char*) override { m_nErrors.fetch_add(1, std::memory_order_relaxed); return true; }

		int GetErrorCount() const { return m_nErrors.load(std::memory_order_relaxed); }

	private:
		std::atomic<int> m_nErrors{0};
	};

public:
	virtual int Initialize(int nArgs, const char** ppArgs, LOptions Options) override
	{
		if (const int ReturnCode = LSuperClass::Initialize(nArgs, ppArgs, Options))
			return ReturnCode;

		m_bComputeTestMode = GetCommandLine().HasSwitch(TESTBED_SWITCH_COMPUTE_TEST);
		m_bStressCreateMode = GetCommandLine().HasSwitch(TESTBED_SWITCH_STRESS_CREATE);
		if (m_bComputeTestMode)
			m_ComputeTestLogger.Reset(new FScopeLogger(&m_ComputeTestErrorLogger));

		FVirtualFileSystem::MountCWD(true);

		// Compile shader
		FGpuShaderCompiler ShaderCompiler;
		FArray<FGpuShaderBinary> ShaderBinaries;
		F_VERIFY(ShaderCompiler.CompileDirectory("shaders/", "*.fshader", { FGpuShaderFormat::OPENGL3, FGpuShaderFormat::OPENGL4, FGpuShaderFormat::SPIR_V, FGpuShaderFormat::SPIR_V_SDL }, ShaderBinaries));
		F_VERIFY(ShaderCompiler.CompileDirectory("shaders_gl4/", "*.fshader", { FGpuShaderFormat::OPENGL4, FGpuShaderFormat::SPIR_V, FGpuShaderFormat::SPIR_V_SDL }, ShaderBinaries));

		// Create multiple windows with different GPU contexts
		const char* aGpuContextClassNames[] = {
#if F_WITH_GPUDRV_OPENGL
			"OpenGL3Drv",
			"OpenGLDrv",
			"Share",
#endif
#if F_WITH_GPUDRV_SDL
			"SDLGpuDrv",
#endif
#if F_WITH_GPUDRV_VULKAN
			"VulkanDrv",
#endif
			"StubGpuDrv",
		};
		const int nWindows = m_bStressCreateMode ? F_ARRAY_LENGTH(aGpuContextClassNames) : F_ARRAY_LENGTH(aGpuContextClassNames) - 1;
		const LDisplayProperties& DisplayProperties = FApplication::GetDisplayProperties(0);

		m_WindowInstances.SetNum(nWindows);

		for (int iWindow = 0; iWindow < nWindows; iWindow++)
		{
			constexpr int nWindowColumns = 3;
			constexpr int nWindowRows = 2;
			constexpr int WindowMargin = 50;
			const ivec2 WindowSize(DisplayProperties.m_Resolution.x / nWindowColumns - 100, DisplayProperties.m_Resolution.y / nWindowRows - 100);
			const ivec2 WindowGridOrigin(
				(DisplayProperties.m_Resolution.x - WindowSize.x * nWindowColumns - WindowMargin * (nWindowColumns - 1)) / 2,
				(DisplayProperties.m_Resolution.y - WindowSize.y * nWindowRows - WindowMargin * (nWindowRows - 1)) / 2);
			const int iWindowColumn = iWindow % nWindowColumns;
			const int iWindowRow = iWindow / nWindowColumns;
			const bool bShareContext = FStringTools::CompareCaseInsensitive(aGpuContextClassNames[iWindow], "share") == 0;
			F_ASSERT(bShareContext && iWindow > 0 || !bShareContext);

			FGpuContextDesc GpuContextDesc;
			GpuContextDesc.m_ValidationLevel = 2;

			FWindowDesc WindowDesc;
			WindowDesc.m_Caption = aGpuContextClassNames[iWindow];
			WindowDesc.m_bResizeable = true;
			WindowDesc.m_bCentered = false;
			WindowDesc.m_Size = WindowSize;
			WindowDesc.m_Position = ivec2(
				WindowGridOrigin.x + iWindowColumn * (WindowSize.x + WindowMargin),
				WindowGridOrigin.y + iWindowRow * (WindowSize.y + WindowMargin));

			// A shared context is the same driver class as the context it shares with
			if (bShareContext)
			{
				GpuContextDesc.m_pShareContext = m_WindowInstances[iWindow - 1].m_Window->GetGpuContext();
				GpuContextDesc.m_ClassName = GpuContextDesc.m_pShareContext->GetClassName();
				WindowDesc.m_Caption = aGpuContextClassNames[iWindow - 1];
				WindowDesc.m_Caption += " (Shared)";
			}
			else
			{
				GpuContextDesc.m_ClassName = aGpuContextClassNames[iWindow];
			}

			// The context is constructed before the window, which derives its driver flags from it
			FGpuContext* pGpuContext = FSafeCast<FGpuContext>(FClassFactory::CreateRaw(GpuContextDesc.m_ClassName));
			if (pGpuContext == nullptr)
			{
				FLog::Error("[Testbed] Failed to create GPU context class '%s'", GpuContextDesc.m_ClassName.GetPtr());

				return 1;
			}

			WindowDesc.m_pGpuContext = pGpuContext;

			// Create window
			m_WindowInstances[iWindow].m_Window = CreateWindow(WindowDesc);

			if (!pGpuContext->Create(m_WindowInstances[iWindow].m_Window.GetPtr(), GpuContextDesc))
			{
				FLog::Error("[Testbed] Failed to initialize GPU context class '%s'", GpuContextDesc.m_ClassName.GetPtr());

				return 1;
			}

			// Create canvas
			m_WindowInstances[iWindow].m_Canvas.Reset(new FCanvas(m_WindowInstances[iWindow].m_Window->GetGpuContext(), 256, 256));

			// Create render context
			m_WindowInstances[iWindow].m_RenderContext.Reset(new FRenderContext);
			m_WindowInstances[iWindow].m_RenderContext->Create(m_WindowInstances[iWindow].m_Window->GetGpuContext(), F_KIBIBYTES(64), F_KIBIBYTES(64), F_KIBIBYTES(16), nullptr);
			m_WindowInstances[iWindow].m_RenderContext->DeclarePass(0, "main", 512, true);

			// Create textures
			FGpuContext* pContext = m_WindowInstances[iWindow].m_Window->GetGpuContext();
			m_WindowInstances[iWindow].m_BrickTexture = CreateBrickTexture(pContext);
			m_WindowInstances[iWindow].m_PlasmaTexture = CreatePlasmaTexture(pContext, 0.0f);
			m_WindowInstances[iWindow].m_CubemapTexture = CreateCubemapTexture(pContext);

			// Create render utilities
			m_WindowInstances[iWindow].m_RenderUtil.Reset(new FRenderUtil(m_WindowInstances[iWindow].m_Window->GetGpuContext()));

			// Load shaders
			for (const FGpuShaderBinary& Binary : ShaderBinaries)
				pContext->StageShaderBinary(FGpuShaderBinary(Binary));
			pContext->CommitShaderBinaries();

			// Create compute + indirect draw resources if compute is supported
			if (pContext->GetCapabilities().m_bSupportsComputeShader)
			{
				constexpr int nTriangles = 16;
				constexpr float32 Dummy = 0.0f;
				m_WindowInstances[iWindow].m_IndirectBuffer.Reset(pContext->CreateBuffer(
					{F_GPU_BUFFER_USAGE_STORAGE_WRITE | F_GPU_BUFFER_USAGE_INDIRECT, F_GPU_USAGE_STATIC, nTriangles * sizeof(FGpuIndirectDrawArgs)}));
				m_WindowInstances[iWindow].m_IndirectDispatchBuffer.Reset(pContext->CreateBuffer(
					{F_GPU_BUFFER_USAGE_STORAGE_WRITE | F_GPU_BUFFER_USAGE_INDIRECT, F_GPU_USAGE_STATIC, sizeof(FGpuIndirectDispatchArgs)}));

				FGpuTextureDesc ComputeTextureDesc;
				ComputeTextureDesc.m_Format = F_GPU_TEXTURE_FORMAT_R32F;
				ComputeTextureDesc.m_Width = 64;
				ComputeTextureDesc.m_Height = 64;
				ComputeTextureDesc.m_Flags = F_GPU_TEXTURE_FLAG_MIPMAPS | F_GPU_TEXTURE_FLAG_STORAGE_RW;
				m_WindowInstances[iWindow].m_ComputeTexture.Reset(pContext->CreateTexture(ComputeTextureDesc));
				m_WindowInstances[iWindow].m_DummyVB.Reset(pContext->CreateBuffer(
					{F_GPU_BUFFER_USAGE_VERTEX, F_GPU_USAGE_STATIC, sizeof(Dummy), &Dummy}));

				// Feature C: SSBO with 16 per-instance positions (NDC x, y) and hue
				struct LInstanceEntry { float32 x, y, hue, pad; };
				constexpr int nInstances = 16;
				LInstanceEntry aInstanceData[nInstances];
				for (int i = 0; i < nInstances; i++)
				{
					aInstanceData[i].x   = -0.70f + float32(i % 4) * 0.47f;
					aInstanceData[i].y   = -0.45f - float32(i / 4) * 0.12f;
					aInstanceData[i].hue = float32(i) / float32(nInstances);
					aInstanceData[i].pad = float32(nInstances);
				}
				m_WindowInstances[iWindow].m_InstanceDataBuffer.Reset(pContext->CreateBuffer(
					{F_GPU_BUFFER_USAGE_STORAGE_READ, F_GPU_USAGE_STATIC, sizeof(aInstanceData), aInstanceData}));
			}
			else
			{
				// Feature A works on all drivers: still need a dummy VB
				constexpr float32 Dummy = 0.0f;
				m_WindowInstances[iWindow].m_DummyVB.Reset(pContext->CreateBuffer(
					{F_GPU_BUFFER_USAGE_VERTEX, F_GPU_USAGE_STATIC, sizeof(Dummy), &Dummy}));
			}

			// Finalize
			m_WindowInstances[iWindow].m_Window->SetCallbacks(this);
			m_WindowInstances[iWindow].m_Window->GetGpuContext()->Deactivate();
		}

		// Start GPU thread
		m_GpuThread.Create();

		// Optional multi-thread CreateXxx stress test that runs against every backend then exits
		if (m_bStressCreateMode)
		{
			m_StressResources.SetNum(m_WindowInstances.GetNum());
			m_nStressFramesElapsed = 0;

			// Count driver and validation errors across every lifecycle phase
			m_StressRenderLogger.Reset(new FScopeLogger(&m_StressErrorLogger));
			m_StressExitCode = CreateStressTextureLifecycleResources() ? 0 : 1;
		}

		// Load font
		FSharedPtr<FTypeFace> TypeFace = FClassFactory::Create<FTypeFace>();
		if (TypeFace == nullptr)
		{
			FLog::Error("[Testbed] Failed to create typeface for font.ttf");
			return 1;
		}

		FUniquePtr<FReader> Reader = FVirtualFileSystem::OpenRead("font.ttf");
		if (Reader == nullptr)
		{
			FLog::Error("[Testbed] Required font file not found: font.ttf");
			return 1;
		}

		if (!TypeFace->Load(*Reader))
		{
			FLog::Error("[Testbed] Failed to load font file: font.ttf");
			return 1;
		}

		m_Font = TypeFace->GetFont(25);
		if (m_Font == nullptr)
		{
			FLog::Error("[Testbed] Failed to create font from font.ttf");
			return 1;
		}

		return 0;
	}

	// ----------------------------------------------------------------
	// Function:	CollectCommandLineDefs
	// Description:	Register the testbed-specific command line switches
	// ----------------------------------------------------------------
	virtual bool CollectCommandLineDefs(FCommandLineDefCollector& rCollector) const override
	{
		return LSuperClass::CollectCommandLineDefs(rCollector) &&
			rCollector.AddSwitch(TESTBED_SWITCH_STRESS_CREATE) &&
			rCollector.AddSwitch(TESTBED_SWITCH_COMPUTE_TEST);
	}

	// ----------------------------------------------------------------
	// Function:	CreateStressTextureLifecycleResources
	// Description:	Queue released heads and retain a texture for the in-flight release phase
	// ----------------------------------------------------------------
	bool CreateStressTextureLifecycleResources()
	{
		bool bPassed = true;
		for (int iWindow = 0; iWindow < m_WindowInstances.GetNum(); iWindow++)
		{
			FGpuContext* pContext = m_WindowInstances[iWindow].m_Window->GetGpuContext();
			LStressResourceSet& rResources = m_StressResources[iWindow];
			const uint32 TextureData = FColor32(255, 0, 255, 255).GetABGR32();
			const uint32 BufferData = 0;

			FGpuTextureDesc TextureDesc;
			TextureDesc.m_Width = 1;
			TextureDesc.m_Height = 1;
			TextureDesc.m_Format = F_GPU_TEXTURE_FORMAT_RGBA8;
			TextureDesc.m_CreateMode = FGpuResourceCreateMode::QUEUED;
			TextureDesc.m_aData[0] = &TextureData;

			FGpuBufferDesc BufferDesc;
			BufferDesc.m_Usage = F_GPU_BUFFER_USAGE_VERTEX;
			BufferDesc.m_Hint = F_GPU_USAGE_STATIC;
			BufferDesc.m_Size = sizeof(BufferData);
			BufferDesc.m_pData = &BufferData;
			BufferDesc.m_CreateMode = FGpuResourceCreateMode::QUEUED;

			// These two resources are released before the GPU thread can admit them
			FGpuTexture* pReleasedTexture = pContext->CreateTexture(TextureDesc);
			FGpuBuffer* pReleasedBuffer = pContext->CreateBuffer(BufferDesc);
			if (pReleasedTexture == nullptr || pReleasedBuffer == nullptr)
				bPassed = false;

			FUniquePtr<FGpuTexture> ReleasedTexture;
			FUniquePtr<FGpuBuffer> ReleasedBuffer;
			ReleasedTexture.Reset(pReleasedTexture);
			ReleasedBuffer.Reset(pReleasedBuffer);
			ReleasedTexture.Reset();
			ReleasedBuffer.Reset();

			FGpuTexture* pInFlightTexture = pContext->CreateTexture(TextureDesc);
			if (pInFlightTexture == nullptr)
				bPassed = false;
			else
				rResources.m_InFlightTexture.Reset(pInFlightTexture);
		}

		if (bPassed)
			FLog::Info("[StressCreate] Queued release-before-admission resources and in-flight texture candidates");
		else
			FLog::Error("[StressCreate] Failed to create an in-flight texture candidate");
		return bPassed;
	}

	// ----------------------------------------------------------------
	// Function:	CreateStressBufferLifecycleResources
	// Description:	Retain one queued buffer per context for the in-flight release phase
	// ----------------------------------------------------------------
	bool CreateStressBufferLifecycleResources()
	{
		bool bPassed = true;
		for (int iWindow = 0; iWindow < m_WindowInstances.GetNum(); iWindow++)
		{
			const uint32 BufferData = 0;
			FGpuBufferDesc Desc;
			Desc.m_Usage = F_GPU_BUFFER_USAGE_VERTEX;
			Desc.m_Hint = F_GPU_USAGE_STATIC;
			Desc.m_Size = sizeof(BufferData);
			Desc.m_pData = &BufferData;
			Desc.m_CreateMode = FGpuResourceCreateMode::QUEUED;

			FGpuContext* pContext = m_WindowInstances[iWindow].m_Window->GetGpuContext();
			FGpuBuffer* pBuffer = pContext->CreateBuffer(Desc);
			if (pBuffer == nullptr)
				bPassed = false;
			else
				m_StressResources[iWindow].m_InFlightBuffer.Reset(pBuffer);
		}

		return bPassed;
	}

	// ----------------------------------------------------------------
	// Function:	RunCreateConcurrencyStress
	// Description:	Hammer all four CreateXxx paths from many worker threads to prove they are thread-safe
	// ----------------------------------------------------------------
	bool RunCreateConcurrencyStress(FGpuContext* pContext, LStressResourceSet& rOut)
	{
		// Bounded counts keep GPU memory reasonable while still forcing heavy contention
		constexpr int nResourcesPerType = 128;
		constexpr int TexSize = 8;

		rOut.m_Textures.SetNum(nResourcesPerType);
		rOut.m_ArrayTextures.SetNum(nResourcesPerType);
		rOut.m_CubeTextures.SetNum(nResourcesPerType);
		rOut.m_Buffers.SetNum(nResourcesPerType);
		rOut.m_Samplers.SetNum(nResourcesPerType);
		rOut.m_TransferBuffers.SetNum(nResourcesPerType);

		std::atomic<int> nFailures(0);

		// A non-null wrapper is not proof of success - backends can return a wrapper with an invalid
		// native handle after a failed create where every failure path logs an error, so count errors
		// during the create window and treat any as a failure
		LErrorCountingLogger ErrorLogger;
		FScopeLogger ScopeLogger(&ErrorLogger);

		// Each job owns a disjoint index range, so writing into the pre-sized arrays needs no lock
		FThreadPool ThreadPool("StressCreate");
		ThreadPool.ParallelFor(nResourcesPerType, [&](int iStart, int iEnd)
		{
			for (int i = iStart; i < iEnd; i++)
			{
				// Texture with a full mip chain of pixel data (exercises the texture upload path
				// that registers into the shared pending-texture list)
				{
					uint32 aTexels[128];	// 8x8 full mip chain is 85 texels
					const uint32 PackedColor = FColor32(uint8(i * 7), uint8(i * 13), uint8(i * 29), uint8(255)).GetABGR32();
					const void* aMipData[F_GPU_MAX_MIP_LEVELS] = {};
					int TexelOffset = 0;
					for (int Dim = TexSize, iMip = 0; Dim >= 1; Dim >>= 1, iMip++)
					{
						uint32* pMip = aTexels + TexelOffset;
						for (int iTexel = 0; iTexel < Dim * Dim; iTexel++)
							pMip[iTexel] = PackedColor;
						aMipData[iMip] = pMip;
						TexelOffset += Dim * Dim;
					}

					FGpuTextureDesc Desc;
					Desc.m_Type = F_GPU_TEXTURE_2D;
					Desc.m_Width = TexSize;
					Desc.m_Height = TexSize;
					Desc.m_Format = F_GPU_TEXTURE_FORMAT_RGBA8;
					Desc.m_Flags = F_GPU_TEXTURE_FLAG_MIPMAPS;
					Desc.m_CreateMode = FGpuResourceCreateMode::QUEUED;
					for (int iMip = 0; iMip < F_GPU_MAX_MIP_LEVELS; iMip++)
						Desc.m_aData[iMip] = aMipData[iMip];

					FGpuTexture* pTexture = pContext->CreateTexture(Desc);
					if (pTexture == nullptr)
						nFailures.fetch_add(1);
					rOut.m_Textures[i] = FUniquePtr<FGpuTexture>(pTexture);
				}

				// Array and cube textures take the same queued path in production, every texture the
				// engine loads is queued and its type comes from the asset header, so both need a
				// type-compatible placeholder while they are pending
				{
					const uint32 PackedColor = FColor32(uint8(i * 11), uint8(i * 5), uint8(i * 17), uint8(255)).GetABGR32();
					uint32 aLayerTexels[F_GPU_CUBE_FACE_COUNT];
					for (int iTexel = 0; iTexel < F_ARRAY_LENGTH(aLayerTexels); iTexel++)
						aLayerTexels[iTexel] = PackedColor;

					FGpuTextureDesc ArrayDesc;
					ArrayDesc.m_Type = F_GPU_TEXTURE_2D_ARRAY;
					ArrayDesc.m_Width = 1;
					ArrayDesc.m_Height = 1;
					ArrayDesc.m_Depth = 1;
					ArrayDesc.m_Format = F_GPU_TEXTURE_FORMAT_RGBA8;
					ArrayDesc.m_CreateMode = FGpuResourceCreateMode::QUEUED;
					ArrayDesc.m_aData[0] = aLayerTexels;

					FGpuTexture* pArrayTexture = pContext->CreateTexture(ArrayDesc);
					if (pArrayTexture == nullptr)
						nFailures.fetch_add(1);
					rOut.m_ArrayTextures[i] = FUniquePtr<FGpuTexture>(pArrayTexture);

					FGpuTextureDesc CubeDesc;
					CubeDesc.m_Type = F_GPU_TEXTURE_CUBE;
					CubeDesc.m_Width = 1;
					CubeDesc.m_Height = 1;
					CubeDesc.m_Format = F_GPU_TEXTURE_FORMAT_RGBA8;
					CubeDesc.m_CreateMode = FGpuResourceCreateMode::QUEUED;
					CubeDesc.m_aData[0] = aLayerTexels;

					FGpuTexture* pCubeTexture = pContext->CreateTexture(CubeDesc);
					if (pCubeTexture == nullptr)
						nFailures.fetch_add(1);
					rOut.m_CubeTextures[i] = FUniquePtr<FGpuTexture>(pCubeTexture);
				}

				// Buffer with initial data (exercises the shared buffer-upload queue and allocator)
				{
					uint32 aBufferData[16];
					for (int iData = 0; iData < F_ARRAY_LENGTH(aBufferData); iData++)
						aBufferData[iData] = uint32(i * 16 + iData);

					FGpuBufferDesc Desc;
					Desc.m_Usage = F_GPU_BUFFER_USAGE_VERTEX;
					Desc.m_Hint = F_GPU_USAGE_STATIC;
					Desc.m_Size = sizeof(aBufferData);
					Desc.m_pData = aBufferData;
					Desc.m_CreateMode = FGpuResourceCreateMode::QUEUED;

					FGpuBuffer* pBuffer = pContext->CreateBuffer(Desc);
					if (pBuffer == nullptr)
						nFailures.fetch_add(1);
					rOut.m_Buffers[i] = FUniquePtr<FGpuBuffer>(pBuffer);
				}

				// Sampler (pure construction with no shared state)
				{
					FGpuSamplerDesc Desc;
					FGpuSampler* pSampler = pContext->CreateSampler(Desc);
					if (pSampler == nullptr)
						nFailures.fetch_add(1);
					rOut.m_Samplers[i] = FUniquePtr<FGpuSampler>(pSampler);
				}

				// Transfer buffer (pure construction with no shared state)
				{
					FGpuTransferBufferDesc Desc;
					Desc.m_Usage = FGpuTransferBufferUsage::UPLOAD;
					Desc.m_Size = 256;
					FGpuTransferBuffer* pTransfer = pContext->CreateTransferBuffer(Desc);
					if (pTransfer == nullptr)
						nFailures.fetch_add(1);
					rOut.m_TransferBuffers[i] = FUniquePtr<FGpuTransferBuffer>(pTransfer);
				}
			}
		});

		// Keep uncommon sampled texture types pending long enough to exercise their type-compatible
		// placeholders. R32F intentionally uses the ordinary floating-point sampler path
		{
			uint32 aVolumeData[8];
			for (int i = 0; i < F_ARRAY_LENGTH(aVolumeData); i++)
				aVolumeData[i] = FColor32(uint8(i * 31), uint8(255 - i * 23), uint8(i * 17), uint8(255)).GetABGR32();

			FGpuTextureDesc Desc;
			Desc.m_Type = F_GPU_TEXTURE_3D;
			Desc.m_Width = 2;
			Desc.m_Height = 2;
			Desc.m_Depth = 2;
			Desc.m_Format = F_GPU_TEXTURE_FORMAT_RGBA8;
			Desc.m_CreateMode = FGpuResourceCreateMode::QUEUED;
			Desc.m_aData[0] = aVolumeData;

			FGpuTexture* pTexture = pContext->CreateTexture(Desc);
			if (pTexture == nullptr)
				nFailures.fetch_add(1);
			else
				rOut.m_VolumeTexture.Reset(pTexture);
		}

		{
			const float32 aFloatData[4] = { 0.0f, 0.33f, 0.66f, 1.0f };
			FGpuTextureDesc Desc;
			Desc.m_Width = 2;
			Desc.m_Height = 2;
			Desc.m_Format = F_GPU_TEXTURE_FORMAT_R32F;
			Desc.m_CreateMode = FGpuResourceCreateMode::QUEUED;
			Desc.m_aData[0] = aFloatData;

			FGpuTexture* pTexture = pContext->CreateTexture(Desc);
			if (pTexture == nullptr)
				nFailures.fetch_add(1);
			else
				rOut.m_FloatTexture.Reset(pTexture);
		}

		const int NullResults = nFailures.load();
		const int LoggedErrors = ErrorLogger.GetErrorCount();
		const bool bPassed = NullResults == 0 && LoggedErrors == 0;

		if (bPassed)
			FLog::Info("[StressCreate] %s: created %d of each resource type across %d worker threads", pContext->GetClassName(), nResourcesPerType, ThreadPool.GetNumThreads());
		else
			FLog::Error("[StressCreate] %s: FAILED with %d null wrappers and %d logged errors", pContext->GetClassName(), NullResults, LoggedErrors);

		return bPassed;
	}

	// ----------------------------------------------------------------
	// Function:	AreStressResourcesResident
	// Description:	Returns true once every queued stress resource is resident
	// ----------------------------------------------------------------
	bool AreStressResourcesResident() const
	{
		for (const LStressResourceSet& ResourceSet : m_StressResources)
		{
			if (ResourceSet.m_VolumeTexture == nullptr || !ResourceSet.m_VolumeTexture->IsResident())
				return false;

			if (ResourceSet.m_FloatTexture == nullptr || !ResourceSet.m_FloatTexture->IsResident())
				return false;

			for (const FUniquePtr<FGpuTexture>& pTexture : ResourceSet.m_Textures)
			{
				if (pTexture == nullptr || !pTexture->IsResident())
					return false;
			}

			for (const FUniquePtr<FGpuTexture>& pTexture : ResourceSet.m_ArrayTextures)
			{
				if (pTexture == nullptr || !pTexture->IsResident())
					return false;
			}

			for (const FUniquePtr<FGpuTexture>& pTexture : ResourceSet.m_CubeTextures)
			{
				if (pTexture == nullptr || !pTexture->IsResident())
					return false;
			}

			for (const FUniquePtr<FGpuBuffer>& pBuffer : ResourceSet.m_Buffers)
			{
				if (pBuffer == nullptr || !pBuffer->IsResident())
					return false;
			}
		}

		return true;
	}

	// ----------------------------------------------------------------
	// Function:	AreStressQueuesEmpty
	// Description:	Returns true when all queued and in-flight work has completed
	// ----------------------------------------------------------------
	bool AreStressQueuesEmpty() const
	{
		for (const LWindowInstance& Instance : m_WindowInstances)
		{
			const FGpuResourceQueueInfo QueueInfo = Instance.m_Window->GetGpuContext()->GetResourceManager()->GetQueueInfo();
			if (QueueInfo.m_ResourceCount != 0 || QueueInfo.m_Bytes != 0)
				return false;
		}
		return true;
	}

	// ----------------------------------------------------------------
	// Function:	ReleasePublishedStressResources
	// Description:	Release the bulk set after every queued resource became resident
	// ----------------------------------------------------------------
	void ReleasePublishedStressResources()
	{
		for (LStressResourceSet& ResourceSet : m_StressResources)
		{
			ResourceSet.m_VolumeTexture.Reset();
			ResourceSet.m_FloatTexture.Reset();
			ResourceSet.m_Textures.ClearAndDeallocate();
			ResourceSet.m_ArrayTextures.ClearAndDeallocate();
			ResourceSet.m_CubeTextures.ClearAndDeallocate();
			ResourceSet.m_Buffers.ClearAndDeallocate();
			ResourceSet.m_Samplers.ClearAndDeallocate();
			ResourceSet.m_TransferBuffers.ClearAndDeallocate();
		}
	}

	virtual void Finalize() override
	{
		LSuperClass::Finalize();

		m_GpuThread.Terminate();

		// Releasing the stress resources only enqueues deferred deletes on their contexts
		// The real GPU object destruction runs later in FGpuContext::Destroy during window teardown
		// which waits for GPU idle first, so release them before the windows while contexts still exist
		m_StressResources.ClearAndDeallocate();
		m_ComputeTestLogger.Reset();
		m_WindowInstances.ClearAndDeallocate();
	}

	virtual void Update(const FStepInfo& StepInfo) override
	{
		LSuperClass::Update(StepInfo);

		m_Time = float32(StepInfo.GetElapsed().ToSecondsF64());

		// In stress-create mode advance deterministic release points around GPU-thread dispatches
		if (m_bStressCreateMode)
		{
			m_GpuThread.Wait();
			m_nStressFramesElapsed++;

			switch (m_StressPhase)
			{
			case LStressPhase::TEXTURE_IN_FLIGHT:
				if (m_nStressRoundsSubmitted >= 1)
				{
					for (LStressResourceSet& Resources : m_StressResources)
						Resources.m_InFlightTexture.Reset();

					if (!CreateStressBufferLifecycleResources())
						m_StressExitCode = 1;
					m_StressPhase = LStressPhase::BUFFER_IN_FLIGHT;
					FLog::Info("[StressCreate] Released submitted textures before completion polling");
				}
				break;

			case LStressPhase::BUFFER_IN_FLIGHT:
				if (m_nStressRoundsSubmitted >= 2)
				{
					for (LStressResourceSet& Resources : m_StressResources)
						Resources.m_InFlightBuffer.Reset();

					bool bAllPassed = true;
					for (int iWindow = 0; iWindow < m_WindowInstances.GetNum(); iWindow++)
					{
						FGpuContext* pContext = m_WindowInstances[iWindow].m_Window->GetGpuContext();
						bAllPassed &= RunCreateConcurrencyStress(pContext, m_StressResources[iWindow]);
					}
					if (!bAllPassed)
						m_StressExitCode = 1;
					m_StressPhase = LStressPhase::WAIT_RESIDENT;
					FLog::Info("[StressCreate] Released submitted buffers before completion polling");
				}
				break;

			case LStressPhase::WAIT_RESIDENT:
				if (AreStressResourcesResident() && AreStressQueuesEmpty())
				{
					ReleasePublishedStressResources();
					m_nStressReleaseRound = m_nStressRoundsSubmitted;
					m_StressPhase = LStressPhase::DRAIN_PUBLISHED;
					FLog::Info("[StressCreate] Released resident resources while dispatching continues");
				}
				break;

			case LStressPhase::DRAIN_PUBLISHED:
				constexpr int StressDeleteDrainRounds = 32;
				if (m_nStressRoundsSubmitted - m_nStressReleaseRound >= StressDeleteDrainRounds)
				{
					const int RenderErrors = m_StressErrorLogger.GetErrorCount();
					const int nBoundWhilePending = m_nStressBoundWhilePending;
					m_StressRenderLogger.Reset();

					if (nBoundWhilePending == 0)
					{
						FLog::Error("[StressCreate] No texture was bound while still pending, the fallback path was never exercised");
						Terminate(1);
						return;
					}

					if (RenderErrors != 0)
					{
						FLog::Error("[StressCreate] FAILED with %d driver or validation errors", RenderErrors);
						Terminate(1);
						return;
					}

					FLog::Info("[StressCreate] Completed lifecycle coverage, bound %d textures while pending across %d frames", nBoundWhilePending, m_nStressFramesElapsed);
					Terminate(m_StressExitCode);
					return;
				}
				break;
			}

			// Only a hang detector, admission is time-limited so a debug build needs a few hundred frames
			// to drain three texture types plus buffers across every context
			constexpr int StressCreateMaxFrames = 1000;
			if (m_nStressFramesElapsed >= StressCreateMaxFrames)
			{
				m_StressRenderLogger.Reset();
				FLog::Error("[StressCreate] Timed out waiting for queued resources to become resident");
				Terminate(1);
				return;
			}

			return;
		}

		// Update dynamic plasma textures
		UpdatePlasmaTextures();

		while (m_CloseWindowBitmask != 0)
		{
			// Deactivate the context on the GPU thread before it is destroyed
			m_GpuThread.Submit(nullptr, nullptr);
			m_GpuThread.Wait();

			const int iWindow = FCpu::BitScanReverse32(m_CloseWindowBitmask);
			FDestruct(m_WindowInstances[iWindow]);
			FPlacementNew<LWindowInstance>(&m_WindowInstances[iWindow]);
			m_CloseWindowBitmask &= ~(F_BIT(iWindow));

			if (iWindow == 0)
				Terminate(0);
		}

		if (GetInputState().IsPressed(F_INPUT_KEY_ESC))
			Terminate(0);
	}

	virtual void BeginRender() override
	{
		m_GpuThread.Wait();
	}

	void RenderCube(FRenderContext* pRC, int32 Priority, const mat4& ModelTransform, const FGpuTexture* pTexture, FGpuBuiltinSampler Sampler, const vec3& LightDir)
	{
		LConstants* pConstants = pRC->Alloc<LConstants>();
		pConstants->m_ViewProjectionTransform = pRC->GetViewProjectionTransform();
		pConstants->m_ModelTransform = ModelTransform;
		pConstants->m_LightDir = vec4(LightDir, 0.0f);

		FGpuBuffer* pVB = pRC->AllocBuffer(F_GPU_BUFFER_USAGE_VERTEX, sizeof(CUBE_VERTICES), CUBE_VERTICES);
		FGpuBuffer* pIB = pRC->AllocBuffer(F_GPU_BUFFER_USAGE_INDEX, sizeof(CUBE_INDICES), CUBE_INDICES);

		FGpuGeometry* pGeometry = pRC->AllocGeometry();
		pGeometry->Create(F_GPU_PRIMITIVE_TRIANGLE_LIST, pVB, pIB, false, sizeof(FCubeVertex), 0, 36);
		pGeometry->DeclareVertexAttrib(F_GPU_VATTRIB_POSITION, 0, 3);
		pGeometry->DeclareVertexAttrib(F_GPU_VATTRIB_NORMAL, 12, 3);
		pGeometry->DeclareVertexAttrib(F_GPU_VATTRIB_TEXCOORD0, 24, 2);

		FGpuGraphicsAttrib* pAttrib = pRC->AllocGraphicsAttrib();
		pAttrib->SetShader("testbed");
		pAttrib->SetVertexAttribUsageMask(F_GPU_VATTRIB_BIT_POSITION | F_GPU_VATTRIB_BIT_NORMAL | F_GPU_VATTRIB_BIT_TEXCOORD0);
		pAttrib->SetShaderConstants(0, pConstants, sizeof(LConstants));
		pAttrib->SetFaceCull(F_GPU_CULL_BACK);
		pAttrib->SetZTest(F_GPU_TEST_LESS);
		pAttrib->SetTexture(0, pTexture, Sampler);

		pRC->RenderGeometry(0, Priority, pAttrib, pGeometry);
	}

	void RenderScene(LWindowInstance& rInstance)
	{
		FWindow* pWindow = rInstance.m_Window;
		FRenderContext* pRC = rInstance.m_RenderContext;

		FViewport Viewport(ivec2(0, 0), pWindow->GetDrawableSize());
		Viewport.SetPerspectiveProjection(FMath::DegToRad(60.0f), 0.001f, 100.0f);

		// Camera orbits around the scene
		const float32 OrbitRadius = 4.0f;
		const vec3 CameraPos(FMath::Sin(m_Time * 0.5f) * OrbitRadius, 1.5f, FMath::Cos(m_Time * 0.5f) * OrbitRadius);
		const vec3 CameraForward = vec3::Normalize(vec3(0.0f, 0.0f, 0.0f) - CameraPos);

		pRC->PushViewport(Viewport);
		pRC->PushViewTransform(FVectorMath::ConstructLookAtMatrix(CameraPos, CameraForward, vec3(0.0f, 1.0f, 0.0f)));

		const vec3 LightDir = vec3::Normalize(vec3(0.5f, 0.8f, 0.3f));

		// Static brick cube with cubemap reflections
		{
			const mat4 ModelTransform = mat4::ConstructTranslation(vec3(-1.0f, 0.0f, 0.0f));
			RenderCubeWithReflection(pRC, 1, ModelTransform, rInstance.m_BrickTexture, rInstance.m_CubemapTexture, LightDir, CameraPos);
		}

		// Smaller static plasma cube
		{
			mat4 ModelTransform = mat4::ConstructScaling(vec3(0.6f, 0.6f, 0.6f));
			ModelTransform = mat4::ConstructTranslation(vec3(1.5f, 0.0f, 0.0f)) * ModelTransform;
			RenderCube(pRC, 2, ModelTransform, rInstance.m_PlasmaTexture, F_GPU_SAMPLER_NEAREST, LightDir);
		}

		pRC->PopViewTransform();
		pRC->PopViewport();
	}

	void RenderCanvas(LWindowInstance& rInstance)
	{
		FWindow* pWindow = rInstance.m_Window;
		FRenderContext* pRC = rInstance.m_RenderContext;
		FCanvas* pCanvas = rInstance.m_Canvas;

		FViewport Viewport(ivec2(0, 0), pWindow->GetDrawableSize());
		Viewport.SetOrthographicProjection();

		FCanvasRect TextRect = Viewport.GetRect();
		TextRect.Resize(-20);

		FString Text;
		Text.Format("Driver: %s\nTime: %f", pWindow->GetGpuContext()->GetClassName(), m_Time);

		pCanvas->PushViewport(FCanvasRect(0, 0, pWindow->GetDrawableSize().x, pWindow->GetDrawableSize().y));
		pCanvas->PaintText(TextRect, Text, m_Font, F_COLOR_WHITE, 0);
		pCanvas->PopViewport();

		pRC->PushViewport(Viewport);
		pCanvas->Render(pRC, 0, 1000);
		pRC->PopViewport();
	}

	void DispatchIndirectGen(LWindowInstance& rInstance, FRenderContext* pRC)
	{
		struct LParams { float32 Time; float32 _Pad[3]; };
		LParams* pParams = pRC->Alloc<LParams>();
		pParams->Time = m_Time;
		pParams->_Pad[0] = pParams->_Pad[1] = pParams->_Pad[2] = 0.0f;

		FGpuComputeAttrib* pDispatchAttrib = pRC->AllocComputeAttrib();
		pDispatchAttrib->SetShader("compute_dispatch_gen");
		pDispatchAttrib->SetStorageBufferRW(0, rInstance.m_IndirectDispatchBuffer.GetPtr());
		pRC->DispatchCompute(0, pDispatchAttrib, 1, 1, 1, F_GPU_BARRIER_INDIRECT);

		FGpuComputeAttrib* pGenerateAttrib = pRC->AllocComputeAttrib();
		pGenerateAttrib->SetShader("compute_indirect_gen");
		pGenerateAttrib->SetShaderConstants(0, pParams, sizeof(LParams));
		pGenerateAttrib->SetStorageBuffer(0, rInstance.m_InstanceDataBuffer.GetPtr());
		pGenerateAttrib->SetStorageBufferRW(0, rInstance.m_IndirectBuffer.GetPtr());
		pGenerateAttrib->SetStorageTextureRW(0, rInstance.m_ComputeTexture.GetPtr(), 1);
		pRC->DispatchComputeIndirect(0, pGenerateAttrib, rInstance.m_IndirectDispatchBuffer.GetPtr(), 0, F_GPU_BARRIER_INDIRECT | F_GPU_BARRIER_SAMPLED_IMAGE);
	}

	void DrawIndirectTriangles(LWindowInstance& rInstance, FRenderContext* pRC)
	{
		FGpuGeometry* pGeometry = pRC->AllocGeometry();
		pGeometry->Create(F_GPU_PRIMITIVE_TRIANGLE_LIST, rInstance.m_DummyVB, false, 4, 0, 48);

		FGpuGraphicsAttrib* pAttrib = pRC->AllocGraphicsAttrib();
		pAttrib->SetShader("compute_indirect_tri");
		pAttrib->SetZTest(F_GPU_TEST_ALWAYS);
		pAttrib->SetZWrite(false);
		pAttrib->SetFaceCull(F_GPU_CULL_NONE);

		pRC->RenderGeometryIndirect(0, 5, pAttrib, pGeometry, rInstance.m_IndirectBuffer, 1, 0, F_GPU_BARRIER_INDIRECT);
	}

	void RenderComputeTexture(LWindowInstance& rInstance, FRenderContext* pRC)
	{
		FGpuGraphicsAttrib* pAttrib = pRC->AllocGraphicsAttrib();
		pAttrib->SetShader("compute_texture");
		pAttrib->SetVertexAttribUsageMask(F_GPU_VATTRIB_BIT_POSITION);
		pAttrib->SetTexture(0, rInstance.m_ComputeTexture, F_GPU_SAMPLER_NEAREST_MIPMAP_CLAMP);
		pAttrib->SetZTest(F_GPU_TEST_ALWAYS);
		pAttrib->SetZWrite(false);
		pAttrib->SetFaceCull(F_GPU_CULL_NONE);

		pRC->RenderGeometry(0, 4, pAttrib, rInstance.m_RenderUtil->GetUnitQuadGeometry(), 0, F_GPU_BARRIER_SAMPLED_IMAGE);
	}

	// Feature A: draw 25 instances of a small triangle using F_INSTANCE_ID for grid layout
	void RenderInstancedTriangles(LWindowInstance& rInstance, FRenderContext* pRC)
	{
		FGpuGeometry* pGeometry = pRC->AllocGeometry();
		pGeometry->Create(F_GPU_PRIMITIVE_TRIANGLE_LIST, rInstance.m_DummyVB, false, 4, 0, 3);

		FGpuGraphicsAttrib* pAttrib = pRC->AllocGraphicsAttrib();
		pAttrib->SetShader("instanced_tri");
		pAttrib->SetZTest(F_GPU_TEST_ALWAYS);
		pAttrib->SetZWrite(false);
		pAttrib->SetFaceCull(F_GPU_CULL_NONE);

		pRC->RenderGeometryInstanced(0, 6, pAttrib, pGeometry, 25, 0);
	}

	// Feature C: draw 16 instances driven by per-instance data in a storage buffer
	void RenderSSBOInstances(LWindowInstance& rInstance, FRenderContext* pRC)
	{
		if (!rInstance.m_InstanceDataBuffer)
			return;

		FGpuGeometry* pGeometry = pRC->AllocGeometry();
		pGeometry->Create(F_GPU_PRIMITIVE_TRIANGLE_LIST, rInstance.m_DummyVB, false, 4, 0, 3);

		FGpuGraphicsAttrib* pAttrib = pRC->AllocGraphicsAttrib();
		pAttrib->SetShader("ssbo_instance");
		pAttrib->SetZTest(F_GPU_TEST_ALWAYS);
		pAttrib->SetZWrite(false);
		pAttrib->SetFaceCull(F_GPU_CULL_NONE);
		pAttrib->SetStorageBuffer(0, rInstance.m_InstanceDataBuffer);

		pRC->RenderGeometryInstanced(0, 7, pAttrib, pGeometry, 16, 0);
	}

	void RenderBlit(LWindowInstance& rInstance)
	{
		FRenderContext* pRC = rInstance.m_RenderContext;

		FGpuGraphicsAttrib* pAttrib = pRC->AllocGraphicsAttrib();
		pAttrib->SetShader("testbed_blit");
		pAttrib->SetVertexAttribUsageMask(F_GPU_VATTRIB_BIT_POSITION);
		pAttrib->SetTexture(0, rInstance.m_SceneFramebuffer->GetColorAttachment(0), F_GPU_SAMPLER_NEAREST_CLAMP);
		pAttrib->SetZTest(F_GPU_TEST_ALWAYS);
		pAttrib->SetZWrite(false);
		pAttrib->SetFaceCull(F_GPU_CULL_NONE);

		pRC->RenderGeometry(0, 200, pAttrib, rInstance.m_RenderUtil->GetUnitQuadGeometry());
	}

	// ----------------------------------------------------------------
	// Function:	RenderQueuedTextureTypes
	// Description:	Sample queued floating-point 2D and 3D textures in one draw
	// ----------------------------------------------------------------
	void RenderQueuedTextureTypes(FRenderContext* pRC, const FGpuTexture* pFloatTexture, const FGpuTexture* pVolumeTexture)
	{
		LConstants* pConstants = pRC->Alloc<LConstants>();
		pConstants->m_ViewProjectionTransform = pRC->GetViewProjectionTransform();
		pConstants->m_ModelTransform = mat4::ConstructTranslation(vec3(0.0f, -2.5f, -20.0f));
		pConstants->m_LightDir = vec4(0.0f);

		FGpuBuffer* pVB = pRC->AllocBuffer(F_GPU_BUFFER_USAGE_VERTEX, sizeof(CUBE_VERTICES), CUBE_VERTICES);
		FGpuBuffer* pIB = pRC->AllocBuffer(F_GPU_BUFFER_USAGE_INDEX, sizeof(CUBE_INDICES), CUBE_INDICES);

		FGpuGeometry* pGeometry = pRC->AllocGeometry();
		pGeometry->Create(F_GPU_PRIMITIVE_TRIANGLE_LIST, pVB, pIB, false, sizeof(FCubeVertex), 0, 36);
		pGeometry->DeclareVertexAttrib(F_GPU_VATTRIB_POSITION, 0, 3);
		pGeometry->DeclareVertexAttrib(F_GPU_VATTRIB_NORMAL, 12, 3);
		pGeometry->DeclareVertexAttrib(F_GPU_VATTRIB_TEXCOORD0, 24, 2);

		FGpuGraphicsAttrib* pAttrib = pRC->AllocGraphicsAttrib();
		pAttrib->SetShader("testbed_queued_types");
		pAttrib->SetVertexAttribUsageMask(F_GPU_VATTRIB_BIT_POSITION | F_GPU_VATTRIB_BIT_NORMAL | F_GPU_VATTRIB_BIT_TEXCOORD0);
		pAttrib->SetShaderConstants(0, pConstants, sizeof(LConstants));
		pAttrib->SetFaceCull(F_GPU_CULL_BACK);
		pAttrib->SetZTest(F_GPU_TEST_LESS);
		pAttrib->SetTexture(0, pFloatTexture, F_GPU_SAMPLER_BILINEAR_CLAMP);
		pAttrib->SetTexture(1, pVolumeTexture, F_GPU_SAMPLER_BILINEAR_CLAMP);

		pRC->RenderGeometry(0, 100, pAttrib, pGeometry);
	}

	// ----------------------------------------------------------------
	// Function:	RenderStressTextures
	// Description:	Draw every queued stress texture, binding the ones that are not resident yet
	// ----------------------------------------------------------------
	void RenderStressTextures(int iWindow, FRenderContext* pRC)
	{
		LWindowInstance& rInstance = m_WindowInstances[iWindow];
		const LStressResourceSet& ResourceSet = m_StressResources[iWindow];

		// RenderCube reads the view-projection transform, so a viewport and view have to be pushed first
		const ivec2 DrawableSize = rInstance.m_Window->GetDrawableSize();
		FViewport Viewport(ivec2(0, 0), DrawableSize);
		Viewport.SetPerspectiveProjection(FMath::DegToRad(60.0f), 0.001f, 100.0f);
		pRC->PushViewport(Viewport);
		pRC->PushViewTransform(FVectorMath::ConstructLookAtMatrix(vec3(0.0f, 0.0f, 0.0f), vec3(0.0f, 0.0f, -1.0f), vec3(0.0f, 1.0f, 0.0f)));

		FGpuSwapchainDesc Swapchain;
		Swapchain.m_Size = DrawableSize;
		pRC->BeginRenderSwapchain(0, &Swapchain, F_GPU_CLEAR_COLOR | F_GPU_CLEAR_DEPTH, FColorTransfer::ToLinear(FColor32(0x000000FFu)));

		// Each cube allocates its own geometry from the frame linear allocator, so sample a spread of
		// indices instead of drawing all of them. Proving the fallback binds does not need volume
		constexpr int nDraws = 8;
		const int Stride = FMax(1, ResourceSet.m_Textures.GetNum() / nDraws);

		for (int iTexture = 0; iTexture < ResourceSet.m_Textures.GetNum(); iTexture += Stride)
		{
			FGpuTexture* pTexture = ResourceSet.m_Textures[iTexture].GetPtr();
			if (pTexture == nullptr)
				continue;

			// Binding a texture the manager has not admitted yet is the case under test, it has to
			// resolve to the fallback rather than to a null or half-created backend texture
			if (!pTexture->IsResident())
				m_nStressBoundWhilePending++;

			const float32 x = float32(iTexture / Stride) * 2.0f - float32(nDraws);
			RenderCube(pRC, iTexture, mat4::ConstructTranslation(vec3(x, 0.0f, -20.0f)), pTexture, F_GPU_SAMPLER_BILINEAR_MIPMAP, vec3(0.0f, 0.0f, -1.0f));
		}

		// The array and cube slots go through testbed_cubemap, the only shader declaring sampler2DArray
		// and samplerCube, so a wrong-type placeholder shows up as a descriptor mismatch under validation
		const int ArrayStride = FMax(1, ResourceSet.m_ArrayTextures.GetNum() / nDraws);
		for (int iTexture = 0; iTexture < ResourceSet.m_ArrayTextures.GetNum(); iTexture += ArrayStride)
		{
			FGpuTexture* pArrayTexture = ResourceSet.m_ArrayTextures[iTexture].GetPtr();
			FGpuTexture* pCubeTexture = ResourceSet.m_CubeTextures[iTexture].GetPtr();
			if (pArrayTexture == nullptr || pCubeTexture == nullptr)
				continue;

			if (!pArrayTexture->IsResident())
				m_nStressBoundWhilePending++;
			if (!pCubeTexture->IsResident())
				m_nStressBoundWhilePending++;

			const float32 x = float32(iTexture / ArrayStride) * 2.0f - float32(nDraws);
			RenderCubeWithReflection(pRC, iTexture, mat4::ConstructTranslation(vec3(x, 2.5f, -20.0f)), pArrayTexture, pCubeTexture, vec3(0.0f, 0.0f, -1.0f), vec3(0.0f, 0.0f, 0.0f));
		}

		if (ResourceSet.m_FloatTexture != nullptr && ResourceSet.m_VolumeTexture != nullptr)
		{
			if (!ResourceSet.m_FloatTexture->IsResident())
				m_nStressBoundWhilePending++;
			if (!ResourceSet.m_VolumeTexture->IsResident())
				m_nStressBoundWhilePending++;
			RenderQueuedTextureTypes(pRC, ResourceSet.m_FloatTexture, ResourceSet.m_VolumeTexture);
		}

		pRC->EndRender(0);

		pRC->PopViewTransform();
		pRC->PopViewport();
	}

	virtual void Render(FWindow* pWindow, const FStepInfo& /*StepInfo*/) override
	{
		const int iWindow = FindWindowIndex(pWindow);
		auto& rInstance = m_WindowInstances[iWindow];
		FRenderContext* pRC = rInstance.m_RenderContext;

		pRC->Clear();

		// Stress mode draws the queued textures so the ones still pending bind their fallback
		if (m_bStressCreateMode)
		{
			RenderStressTextures(iWindow, pRC);
			pRC->EndFrame(0);
			pRC->SubmitPass(0, m_GpuThread);
			if (iWindow == m_WindowInstances.GetNum() - 1)
				m_nStressRoundsSubmitted++;
			return;
		}

		// Lazily create or recreate framebuffer when window size changes
		const ivec2 DrawableSize = pWindow->GetDrawableSize();
		if (!rInstance.m_SceneFramebuffer || rInstance.m_SceneFramebuffer->GetDimensions() != DrawableSize)
		{
			rInstance.m_SceneFramebuffer = FUniquePtr<FGpuFramebuffer>(new FGpuFramebuffer);
			rInstance.m_SceneFramebuffer->Create(pWindow->GetGpuContext(), DrawableSize.x, DrawableSize.y);
			rInstance.m_SceneFramebuffer->AttachTexture(F_GPU_TEXTURE_FORMAT_RGBA8);
			rInstance.m_SceneFramebuffer->AttachTexture(F_GPU_TEXTURE_FORMAT_Z32F);
		}

		// Dispatch compute to generate indirect draw arguments
		if (rInstance.m_IndirectBuffer && rInstance.m_IndirectDispatchBuffer && rInstance.m_ComputeTexture)
			DispatchIndirectGen(rInstance, pRC);

		// Render scene to offscreen framebuffer with depth buffer
		pRC->BeginRender(0, rInstance.m_SceneFramebuffer, 0, F_GPU_CLEAR_COLOR | F_GPU_CLEAR_DEPTH, FColorTransfer::ToLinear(FColor32(0x1D344AFFu)));
		RenderScene(rInstance);
		if (rInstance.m_ComputeTexture)
			RenderComputeTexture(rInstance, pRC);
		if (rInstance.m_IndirectBuffer && rInstance.m_IndirectDispatchBuffer && rInstance.m_ComputeTexture)
			DrawIndirectTriangles(rInstance, pRC);
		RenderInstancedTriangles(rInstance, pRC);
		RenderSSBOInstances(rInstance, pRC);
		pRC->EndRender(0);

		// Blit framebuffer color to swapchain, then draw UI canvas on top
		FGpuSwapchainDesc Swapchain;
		Swapchain.m_Size = DrawableSize;
		pRC->BeginRenderSwapchain(0, &Swapchain, F_GPU_CLEAR_COLOR, FColorTransfer::ToLinear(FColor32(0x000000FFu)));
		RenderBlit(rInstance);
		RenderCanvas(rInstance);
		pRC->EndRender(0);

		pRC->SubmitPass(0, m_GpuThread);

		if (m_bComputeTestMode && iWindow == 0)
		{
			m_nComputeTestFrames++;
			if (m_nComputeTestFrames >= 60)
			{
				m_GpuThread.Wait();
				const int nErrors = m_ComputeTestErrorLogger.GetErrorCount();
				m_ComputeTestLogger.Reset();
				if (nErrors == 0)
					FLog::Info("[ComputeTest] Completed without driver or validation errors");
				else
					FLog::Error("[ComputeTest] FAILED with %d driver or validation errors", nErrors);
				Terminate(nErrors == 0 ? 0 : 1);
			}
		}
	}

	virtual void OnWindowClose(FWindow* pWindow) override
	{
		const int iWindow = FindWindowIndex(pWindow);
		m_CloseWindowBitmask |= F_BIT(iWindow);
	}

	virtual void OnWindowExposed(FWindow*) override { }
	virtual void OnWindowFocusChanged(FWindow*, bool /*bFocus*/) override { }
	virtual void OnWindowResize(FWindow*, const ivec2& /*NewSize*/) override { }
	virtual void OnDropFile(FWindow*, const FPath& /*File*/) override { }
	virtual void OnDropText(FWindow*, const FString& /*Text*/) override { }

	int FindWindowIndex(const FWindow* pWindow) const
	{
		int iWindow = -1;
		for (int i = 0; i < m_WindowInstances.GetNum(); i++)
		{
			if (m_WindowInstances[i].m_Window == pWindow)
			{
				iWindow = i;
				break;
			}
		}
		F_ASSERT(iWindow != -1);
		return iWindow;
	}

	struct LCubemapConstants
	{
		mat4 m_ViewProjectionTransform;
		mat4 m_ModelTransform;
		vec4 m_LightDir;
		vec4 m_CameraPos;
		vec4 m_TexParams;	// x = texture array frame index
	};

	void RenderCubeWithReflection(FRenderContext* pRC, int32 Priority, const mat4& ModelTransform, const FGpuTexture* pDiffuse, const FGpuTexture* pCubemap, const vec3& LightDir, const vec3& CameraPos)
	{
		LCubemapConstants* pConstants = pRC->Alloc<LCubemapConstants>();
		pConstants->m_ViewProjectionTransform = pRC->GetViewProjectionTransform();
		pConstants->m_ModelTransform = ModelTransform;
		pConstants->m_LightDir = vec4(LightDir, 0.0f);
		pConstants->m_CameraPos = vec4(CameraPos, 0.0f);

		constexpr int NumBrickFrames = 16;
		constexpr float32 FramesPerSecond = 16.0f;
		pConstants->m_TexParams = vec4(float32(int(m_Time * FramesPerSecond) % NumBrickFrames), 0.0f, 0.0f, 0.0f);

		FGpuBuffer* pVB = pRC->AllocBuffer(F_GPU_BUFFER_USAGE_VERTEX, sizeof(CUBE_VERTICES), CUBE_VERTICES);
		FGpuBuffer* pIB = pRC->AllocBuffer(F_GPU_BUFFER_USAGE_INDEX, sizeof(CUBE_INDICES), CUBE_INDICES);

		FGpuGeometry* pGeometry = pRC->AllocGeometry();
		pGeometry->Create(F_GPU_PRIMITIVE_TRIANGLE_LIST, pVB, pIB, false, sizeof(FCubeVertex), 0, 36);
		pGeometry->DeclareVertexAttrib(F_GPU_VATTRIB_POSITION, 0, 3);
		pGeometry->DeclareVertexAttrib(F_GPU_VATTRIB_NORMAL, 12, 3);
		pGeometry->DeclareVertexAttrib(F_GPU_VATTRIB_TEXCOORD0, 24, 2);

		FGpuGraphicsAttrib* pAttrib = pRC->AllocGraphicsAttrib();
		pAttrib->SetShader("testbed_cubemap");
		pAttrib->SetVertexAttribUsageMask(F_GPU_VATTRIB_BIT_POSITION | F_GPU_VATTRIB_BIT_NORMAL | F_GPU_VATTRIB_BIT_TEXCOORD0);
		pAttrib->SetShaderConstants(0, pConstants, sizeof(LCubemapConstants));
		pAttrib->SetFaceCull(F_GPU_CULL_BACK);
		pAttrib->SetZTest(F_GPU_TEST_LESS);
		pAttrib->SetTexture(0, pDiffuse, F_GPU_SAMPLER_BILINEAR_CLAMP);
		pAttrib->SetTexture(1, pCubemap, F_GPU_SAMPLER_BILINEAR_CLAMP);

		pRC->RenderGeometry(0, Priority, pAttrib, pGeometry);
	}

	FUniquePtr<FGpuTexture> CreateCubemapTexture(FGpuContext* pContext)
	{
		constexpr int Size = 64;
		constexpr int BytesPerPixel = 4;
		constexpr int FaceBytes = Size * Size * BytesPerPixel;

		// One solid color per face: +X=red, -X=cyan, +Y=green, -Y=magenta, +Z=blue, -Z=yellow
		const FColor32 aFaceColors[F_GPU_CUBE_FACE_COUNT] =
		{
			FColor32(255,   0,   0, 255),  // +X  red
			FColor32(  0, 255, 255, 255),  // -X  cyan
			FColor32(  0, 255,   0, 255),  // +Y  green
			FColor32(255,   0, 255, 255),  // -Y  magenta
			FColor32(  0,   0, 255, 255),  // +Z  blue
			FColor32(255, 255,   0, 255),  // -Z  yellow
		};

		FArray<uint8> Data;
		Data.SetNum(FaceBytes * F_GPU_CUBE_FACE_COUNT);
		for (int iFace = 0; iFace < F_GPU_CUBE_FACE_COUNT; iFace++)
		{
			uint32* pFace = reinterpret_cast<uint32*>(Data.GetPtr() + iFace * FaceBytes);
			const uint32 PackedColor = aFaceColors[iFace].GetABGR32();
			for (int i = 0; i < Size * Size; i++)
				pFace[i] = PackedColor;
		}

		FGpuTextureDesc Desc;
		Desc.m_Type = F_GPU_TEXTURE_CUBE;
		Desc.m_Width = Size;
		Desc.m_Height = Size;
		Desc.m_Format = F_GPU_TEXTURE_FORMAT_RGBA8;
		Desc.m_aData[0] = Data.GetPtr();
		return FUniquePtr<FGpuTexture>(pContext->CreateTexture(Desc));
	}

	FUniquePtr<FGpuTexture> CreateBrickTexture(FGpuContext* pContext)
	{
		constexpr int Size = 256;
		constexpr int NumFrames = 16;
		constexpr int BytesPerPixel = 4;
		constexpr int FramePixels = Size * Size;
		constexpr int ShiftPerFrame = 2;	// 2 px per frame; 16x2=32 = 2xBrickHeight = full visual period -> seamless loop

		const int BrickHeight = 16;
		const int BrickWidth = 32;
		const FColor32 BrickColor(0xA6342DFFu);
		const FColor32 MortarColor(220, 220, 220, 255);

		// Base brick tile (unrepeated, SizexSize)
		FArray<uint32> BaseTile;
		BaseTile.SetNum(Size * Size);
		for (int y = 0; y < Size; y++)
		{
			const int BrickRow = y / BrickHeight;
			for (int x = 0; x < Size; x++)
			{
				const bool bIsMortar = (y % BrickHeight == 0) || (((x + (BrickRow % 2) * (BrickWidth / 2)) % BrickWidth) == 0);
				BaseTile[y * Size + x] = (bIsMortar ? MortarColor : BrickColor).GetABGR32();
			}
		}

		// Each frame shifts the tile upward by iFrame * ShiftPerFrame pixels (wraps around)
		FArray<uint8> AllFrameData;
		AllFrameData.SetNum(FramePixels * NumFrames * BytesPerPixel);

		for (int iFrame = 0; iFrame < NumFrames; iFrame++)
		{
			uint32* pFrame = reinterpret_cast<uint32*>(AllFrameData.GetPtr() + iFrame * FramePixels * BytesPerPixel);
			const int YOffset = iFrame * ShiftPerFrame;
			for (int y = 0; y < Size; y++)
			{
				const int SrcY = (y + YOffset) % Size;
				FMemory::Copy(pFrame + y * Size, BaseTile.GetPtr() + SrcY * Size, Size * BytesPerPixel);
			}
		}

		FGpuTextureDesc Desc;
		Desc.m_Type = F_GPU_TEXTURE_2D_ARRAY;
		Desc.m_Width = Size;
		Desc.m_Height = Size;
		Desc.m_Depth = NumFrames;
		Desc.m_Format = F_GPU_TEXTURE_FORMAT_RGBA8;
		Desc.m_aData[0] = AllFrameData.GetPtr();
		return FUniquePtr<FGpuTexture>(pContext->CreateTexture(Desc));
	}

	FUniquePtr<FGpuTexture> CreatePlasmaTexture(FGpuContext* pContext, float32 Time)
	{
		constexpr int Size = 64;

		FArray<uint32> Data;
		Data.SetNum(Size * Size);
		GeneratePlasmaPixels(Data.GetPtr(), Size, Time);

		FGpuTextureDesc Desc;
		Desc.m_Width = Size;
		Desc.m_Height = Size;
		Desc.m_Format = F_GPU_TEXTURE_FORMAT_RGBA8;
		Desc.m_aData[0] = Data.GetPtr();
		return FUniquePtr<FGpuTexture>(pContext->CreateTexture(Desc));
	}

	void UpdatePlasmaTextures()
	{
		constexpr int Size = 64;
		constexpr int nBytes = Size * Size * 4;

		for (int i = 0; i < m_WindowInstances.GetNum(); i++)
		{
			if (!m_WindowInstances[i].m_PlasmaTexture)
				continue;

			uint8* pNewData = new uint8[nBytes];
			GeneratePlasmaPixels(reinterpret_cast<uint32*>(pNewData), Size, m_Time);

			FGpuContext* pContext = m_WindowInstances[i].m_Window->GetGpuContext();
			FGpuTextureDesc Desc;
			Desc.m_Width = Size;
			Desc.m_Height = Size;
			Desc.m_Format = F_GPU_TEXTURE_FORMAT_RGBA8;
			Desc.m_aData[0] = pNewData;
			m_WindowInstances[i].m_PlasmaTexture.Reset(pContext->CreateTexture(Desc));

			delete[] pNewData;
		}
	}

	static void GeneratePlasmaPixels(uint32* pPixels, int Size, float32 Time)
	{
		const float32 InvSize = 1.0f / float32(Size);
		for (int y = 0; y < Size; y++)
		{
			for (int x = 0; x < Size; x++)
			{
				const float32 fx = float32(x) * InvSize;
				const float32 fy = float32(y) * InvSize;

				float32 v = 0.0f;
				v += FMath::Sin(fx * 10.0f + Time * 1.0f);
				v += FMath::Sin(fy * 8.0f + Time * 1.3f);
				v += FMath::Sin((fx + fy) * 6.0f + Time * 0.7f);
				v += FMath::Sin(FMath::Sqrt(fx * fx + fy * fy) * 12.0f - Time * 2.0f);
				v = v * 0.25f + 0.5f;

				const uint8 r = uint8(FClamp(FMath::Sin(v * FMath::Numbers<float32>::PI) * 255.0f, 0.0f, 255.0f));
				const uint8 g = uint8(FClamp(FMath::Sin(v * FMath::Numbers<float32>::PI + 2.094f) * 255.0f, 0.0f, 255.0f));
				const uint8 b = uint8(FClamp(FMath::Sin(v * FMath::Numbers<float32>::PI + 4.189f) * 255.0f, 0.0f, 255.0f));
				pPixels[y * Size + x] = FColor32(r, g, b, uint8(255)).GetABGR32();
			}
		}
	}

private:
	FArray<LWindowInstance> m_WindowInstances;
	FArray<LStressResourceSet> m_StressResources;
	FSharedPtr<FFont> m_Font;
	FGpuThread m_GpuThread;
	uint32 m_CloseWindowBitmask = 0;
	float32 m_Time = 0.0f;
	bool m_bStressCreateMode = false;
	bool m_bComputeTestMode = false;
	LStressPhase m_StressPhase = LStressPhase::TEXTURE_IN_FLIGHT;
	int m_nStressFramesElapsed = 0;
	int m_nStressRoundsSubmitted = 0;
	int m_nStressReleaseRound = 0;
	int m_nStressBoundWhilePending = 0;
	int m_StressExitCode = 0;
	LErrorCountingLogger m_StressErrorLogger;
	FUniquePtr<FScopeLogger> m_StressRenderLogger;
	int m_nComputeTestFrames = 0;
	LErrorCountingLogger m_ComputeTestErrorLogger;
	FUniquePtr<FScopeLogger> m_ComputeTestLogger;
};

int FMain(int nArgs, const char** ppArgs)
{
	FSharedPtr<FApplication> App(new FTestApplication);
	App->ClassConstruct(App);
	return App->Main(nArgs, ppArgs);
}
