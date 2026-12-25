// ----------------------------------------------------------------
// File: window_sdl.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <SDL3/SDL.h>
#include <framework/base/platform/filesystem.h>
#include <framework/graphics/gpu/gpu_context.h>
#include "window_sdl.h"

// ----------------------------------------------------------------
// Struct:		FStartupConcealment
// Description:	N/A
// ----------------------------------------------------------------
struct FStartupConcealment
{
	bool m_bEnabled;
	bool m_bResetX11CompositorBypassHint;
};

// ----------------------------------------------------------------
// Function:	ConfigureStartupConcealment
// Description:	Configure opacity concealment for window startup
// ----------------------------------------------------------------
static FStartupConcealment ConfigureStartupConcealment(const FWindowDesc& Info)
{
	FStartupConcealment Concealment;
	Concealment.m_bEnabled = Info.m_bConcealUntilFirstPresent;
	Concealment.m_bResetX11CompositorBypassHint = false;

	if (!Concealment.m_bEnabled)
		return Concealment;

#if defined F_PLATFORM_LINUX || defined F_PLATFORM_FREEBSD
	const char* pVideoDriver = SDL_GetCurrentVideoDriver();
	if (pVideoDriver != nullptr && SDL_strcmp(pVideoDriver, "x11") == 0)
	{
		const char* pBypassCompositorHint = SDL_GetHint(SDL_HINT_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR);
		if (pBypassCompositorHint == nullptr)
		{
			if (!SDL_SetHint(SDL_HINT_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR, "0"))
			{
				FLog::Warning("[SDLApp] Failed to configure X11 composition for concealed window creation");
				Concealment.m_bEnabled = false;
				return Concealment;
			}

			Concealment.m_bResetX11CompositorBypassHint = true;
		}
		else if (SDL_GetHintBoolean(SDL_HINT_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR, true))
		{
			FLog::Warning("[SDLApp] X11 compositor bypass prevents concealed window creation");
			Concealment.m_bEnabled = false;
		}
	}
#endif

	return Concealment;
}

// ----------------------------------------------------------------
// Function:	GetUsableDisplayBounds
// Description:	Returns true if display bounds could be resolved
// ----------------------------------------------------------------
static bool GetUsableDisplayBounds(SDL_DisplayID DisplayID, SDL_Rect& Bounds)
{
	if (SDL_GetDisplayUsableBounds(DisplayID, &Bounds))
		return true;

	return SDL_GetDisplayBounds(DisplayID, &Bounds);
}

// ----------------------------------------------------------------
// Function:	GetRectIntersectionArea
// Description:	Returns the overlapping area of two rects
// ----------------------------------------------------------------
static int64 GetRectIntersectionArea(const SDL_Rect& A, const SDL_Rect& B)
{
	const int Left = FMax(A.x, B.x);
	const int Top = FMax(A.y, B.y);
	const int Right = FMin(A.x + A.w, B.x + B.w);
	const int Bottom = FMin(A.y + A.h, B.y + B.h);

	if (Right <= Left || Bottom <= Top)
		return 0;

	return int64(Right - Left) * int64(Bottom - Top);
}

// ----------------------------------------------------------------
// Function:	FindBestDisplayBounds
// Description:	Returns true if any display bounds could be resolved
// ----------------------------------------------------------------
static bool FindBestDisplayBounds(const SDL_Rect& Rect, SDL_Rect& Bounds, bool& bOverlapsDisplay)
{
	int nDisplays = 0;
	SDL_DisplayID* pDisplays = SDL_GetDisplays(&nDisplays);
	if (pDisplays == nullptr)
		return false;

	bool bFoundDisplay = false;
	bOverlapsDisplay = false;
	int64 BestArea = 0;
	for (int i = 0; i < nDisplays; i++)
	{
		SDL_Rect DisplayBounds;
		if (!GetUsableDisplayBounds(pDisplays[i], DisplayBounds))
			continue;

		const int64 Area = GetRectIntersectionArea(Rect, DisplayBounds);
		if (!bFoundDisplay || Area > BestArea)
		{
			Bounds = DisplayBounds;
			BestArea = Area;
			bFoundDisplay = true;
		}

		if (Area > 0)
			bOverlapsDisplay = true;
	}

	SDL_free(pDisplays);
	return bFoundDisplay;
}

// ----------------------------------------------------------------
// Function:	ClampWindowRect
// Description:	N/A
// ----------------------------------------------------------------
static SDL_Rect ClampWindowRect(const SDL_Rect& Rect, const SDL_Rect& Bounds)
{
	const int Width = FMin(Rect.w, Bounds.w);
	const int Height = FMin(Rect.h, Bounds.h);

	return {
		FClamp(Rect.x, Bounds.x, Bounds.x + Bounds.w - Width),
		FClamp(Rect.y, Bounds.y, Bounds.y + Bounds.h - Height),
		Width,
		Height,
	};
}

// ----------------------------------------------------------------
// Function:	ClampWindowToDisplay
// Description:	N/A
// ----------------------------------------------------------------
static void ClampWindowToDisplay(SDL_Window* pWindow)
{
	SDL_Rect ClientRect;
	SDL_GetWindowPosition(pWindow, &ClientRect.x, &ClientRect.y);
	SDL_GetWindowSize(pWindow, &ClientRect.w, &ClientRect.h);

	// SDL reports the client area without the borders
	int Top = 0;
	int Left = 0;
	int Bottom = 0;
	int Right = 0;
	SDL_GetWindowBordersSize(pWindow, &Top, &Left, &Bottom, &Right);

	const SDL_Rect FrameRect = { ClientRect.x - Left, ClientRect.y - Top, ClientRect.w + Left + Right, ClientRect.h + Top + Bottom };

	SDL_Rect DisplayBounds;
	bool bOverlapsDisplay = false;
	if (!FindBestDisplayBounds(FrameRect, DisplayBounds, bOverlapsDisplay))
		return;

	const SDL_Rect ClampedRect = ClampWindowRect(FrameRect, DisplayBounds);
	if (SDL_RectsEqual(&ClampedRect, &FrameRect))
		return;

	SDL_SetWindowSize(pWindow, ClampedRect.w - Left - Right, ClampedRect.h - Top - Bottom);
	SDL_SetWindowPosition(pWindow, ClampedRect.x + Left, ClampedRect.y + Top);
	SDL_SyncWindow(pWindow);
}

// ----------------------------------------------------------------
// Function:	GetGpuWindowFlags
// Description:	Return the SDL window flags required by the selected GPU driver
// ----------------------------------------------------------------
static SDL_WindowFlags GetGpuWindowFlags(const FGpuContext* pGpuContext)
{
	const FString ClassName = pGpuContext->GetClassName();

	if (ClassName.Find("OpenGL") != F_STRING_INVALID_POSITION)
		return SDL_WINDOW_OPENGL;
	if (ClassName.Find("Vulkan") != F_STRING_INVALID_POSITION)
		return SDL_WINDOW_VULKAN;

	return 0;
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// ----------------------------------------------------------------
// Function:	FWindow_SDL
// Description:	N/A
// ----------------------------------------------------------------
FWindow_SDL::FWindow_SDL()
{
	m_pSDLWindow = nullptr;
	m_NormalPosition = ivec2(0, 0);
	m_NormalSize = ivec2(0, 0);
	m_bTrackNormalGeometry = true;
	m_bMouseFocus = false;
	m_bKeyboardFocus = false;
	m_bResizeContent = false;
	m_bConcealed = false;
}

// ----------------------------------------------------------------
// Function:	~FWindow_SDL
// Description:	N/A
// ----------------------------------------------------------------
FWindow_SDL::~FWindow_SDL()
{
	SDL_StopTextInput(m_pSDLWindow);
	SDL_DestroyWindow(m_pSDLWindow);

	m_pSDLWindow = nullptr;
}

// ----------------------------------------------------------------
// Function:	Show
// Description:	N/A
// ----------------------------------------------------------------
void FWindow_SDL::Show()
{
	if (SDL_ShowWindow(m_pSDLWindow))
		SDL_StartTextInput(m_pSDLWindow); // TODO: Move to FUserInterface and FTextBox
}

// ----------------------------------------------------------------
// Function:	Hide
// Description:	N/A
// ----------------------------------------------------------------
void FWindow_SDL::Hide()
{
	if (SDL_HideWindow(m_pSDLWindow))
		SDL_StopTextInput(m_pSDLWindow); // TODO: Move to FUserInterface and FTextBox
}

// ----------------------------------------------------------------
// Function:	SetOpacity
// Description:	N/A
// ----------------------------------------------------------------
bool FWindow_SDL::SetOpacity(float Opacity)
{
	return SDL_SetWindowOpacity(m_pSDLWindow, Opacity);
}

// ----------------------------------------------------------------
// Function:	SetRelativeMouseMode
// Description:	N/A
// ----------------------------------------------------------------
bool FWindow_SDL::SetRelativeMouseMode(bool bEnabled)
{
	if (SDL_GetWindowRelativeMouseMode(m_pSDLWindow) == bEnabled)
		return true;

	if (bEnabled)
	{
		// Remember where the cursor was hidden so leaving the mode can put it back
		float32 x = 0.0f;
		float32 y = 0.0f;
		SDL_GetMouseState(&x, &y);

		m_RelativeMouseRestorePosition = ivec2(int(x), int(y));
	}
	else
	{
		// Warp while still in relative mode, where SDL emits no motion event for it
		SDL_WarpMouseInWindow(m_pSDLWindow, float32(m_RelativeMouseRestorePosition.x), float32(m_RelativeMouseRestorePosition.y));
	}

	if (SDL_SetWindowRelativeMouseMode(m_pSDLWindow, bEnabled))
		return true;

	FLog::Warning("[SDLApp] SDL_SetWindowRelativeMouseMode(%d) failed with error message '%s'", int(bEnabled), SDL_GetError());

	return false;
}

// ----------------------------------------------------------------
// Function:	Reveal
// Description:	Make a window that was created concealed visible, after the first frame is presented
// ----------------------------------------------------------------
void FWindow_SDL::Reveal()
{
	if (!m_bConcealed)
		return;

	if (!SetOpacity(1.0f))
	{
		// Keep the concealed state so a later call can retry restoring opacity
		FLog::Warning("[SDLApp] Failed to restore window opacity on reveal");
		return;
	}

	m_bConcealed = false;
}

// ----------------------------------------------------------------
// Function:	SetCaption
// Description:	N/A
// ----------------------------------------------------------------
void FWindow_SDL::SetCaption(const FString& Caption)
{
	SDL_SetWindowTitle(m_pSDLWindow, Caption.GetPtr());
}

// ----------------------------------------------------------------
// Function:	SetPosition
// Description:	N/A
// ----------------------------------------------------------------
void FWindow_SDL::SetPosition(const ivec2& Position) const
{
	SDL_SetWindowPosition(m_pSDLWindow, Position.x, Position.y);
}

// ----------------------------------------------------------------
// Function:	GetPosition
// Description:	N/A
// ----------------------------------------------------------------
ivec2 FWindow_SDL::GetPosition() const
{
	ivec2 Position;
	SDL_GetWindowPosition(m_pSDLWindow, &Position.x, &Position.y);
	return Position;
}

// ----------------------------------------------------------------
// Function:	GetSize
// Description:	N/A
// ----------------------------------------------------------------
ivec2 FWindow_SDL::GetSize() const
{
	int Width = 0;
	int Height = 0;
	SDL_GetWindowSize(m_pSDLWindow, &Width, &Height);
	return ivec2(Width, Height);
}

// ----------------------------------------------------------------
// Function:	SetMaximized
// Description:	N/A
// ----------------------------------------------------------------
void FWindow_SDL::SetMaximized(bool bMaximized)
{
	m_bTrackNormalGeometry = !bMaximized;

	if (bMaximized)
		SDL_MaximizeWindow(m_pSDLWindow);
	else
		SDL_RestoreWindow(m_pSDLWindow);
}

// ----------------------------------------------------------------
// Function:	IsMaximized
// Description:	N/A
// ----------------------------------------------------------------
bool FWindow_SDL::IsMaximized() const
{
	return (SDL_GetWindowFlags(m_pSDLWindow) & SDL_WINDOW_MAXIMIZED) != 0;
}

// ----------------------------------------------------------------
// Function:	IsMinimized
// Description:	N/A
// ----------------------------------------------------------------
bool FWindow_SDL::IsMinimized() const
{
	return (SDL_GetWindowFlags(m_pSDLWindow) & SDL_WINDOW_MINIMIZED) != 0;
}

// ----------------------------------------------------------------
// Function:	GetDrawableSize
// Description:	N/A
// ----------------------------------------------------------------
ivec2 FWindow_SDL::GetDrawableSize() const
{
	int Width = 0;
	int Height = 0;
	SDL_GetWindowSizeInPixels(m_pSDLWindow, &Width, &Height);
	return ivec2(Width, Height);
}

// ----------------------------------------------------------------
// Function:	GetDisplayScale
// Description:	N/A
// ----------------------------------------------------------------
float32 FWindow_SDL::GetDisplayScale() const
{
	const float32 Scale = SDL_GetWindowDisplayScale(m_pSDLWindow);
	return FMax(Scale, 1.0f);
}

// ----------------------------------------------------------------
// Function:	GetDisplayRefreshRate
// Description:	N/A
// ----------------------------------------------------------------
float32 FWindow_SDL::GetDisplayRefreshRate() const
{
	const SDL_DisplayMode* pDisplayMode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(m_pSDLWindow));
	return pDisplayMode != nullptr ? pDisplayMode->refresh_rate : 0.0f;
}

// ----------------------------------------------------------------
// Function:	LockFramebuffer
// Description:	N/A
// ----------------------------------------------------------------
uint32* FWindow_SDL::LockFramebuffer()
{
	SDL_Surface* pWindowSurface = SDL_GetWindowSurface(m_pSDLWindow);
	SDL_LockSurface(pWindowSurface);
	return reinterpret_cast<uint32*>(pWindowSurface->pixels);
}

// ----------------------------------------------------------------
// Function:	UnlockFramebuffer
// Description:	N/A
// ----------------------------------------------------------------
void FWindow_SDL::UnlockFramebuffer()
{
	SDL_Surface* pWindowSurface = SDL_GetWindowSurface(m_pSDLWindow);
	SDL_UnlockSurface(pWindowSurface);
	SDL_UpdateWindowSurface(m_pSDLWindow);
}

// ----------------------------------------------------------------
// Function:	GetOSHandle
// Description:	N/A
// ----------------------------------------------------------------
void* FWindow_SDL::GetOSHandle()
{
#if defined F_PLATFORM_WINDOWS
	return SDL_GetPointerProperty(SDL_GetWindowProperties(m_pSDLWindow), SDL_PROP_WINDOW_WIN32_HWND_POINTER, NULL);
#elif defined F_PLATFORM_MACOS
	return SDL_GetPointerProperty(SDL_GetWindowProperties(m_pSDLWindow), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, NULL);
#elif defined F_PLATFORM_LINUX || defined F_PLATFORM_FREEBSD
	if (SDL_strcmp(SDL_GetCurrentVideoDriver(), "x11") == 0)
	{
		return reinterpret_cast<void*>(SDL_GetNumberProperty(SDL_GetWindowProperties(m_pSDLWindow), SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
	}
	else if (SDL_strcmp(SDL_GetCurrentVideoDriver(), "wayland") == 0)
	{
		struct wl_surface* surface = (struct wl_surface*)SDL_GetPointerProperty(SDL_GetWindowProperties(m_pSDLWindow), SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER, NULL);
		return surface;
	}

	return nullptr;
#else
#	error "Unsupported platform"
#endif
}

// ----------------------------------------------------------------
// Function:	Create
// Description:	N/A
// ----------------------------------------------------------------
bool FWindow_SDL::Create(const FWindowDesc& Info)
{
	F_ASSERT_MSG(!(Info.m_bHidden && Info.m_bConcealUntilFirstPresent), "m_bHidden and m_bConcealUntilFirstPresent are mutually exclusive");

	const FStartupConcealment StartupConcealment = ConfigureStartupConcealment(Info);

	// Always render at native resolution
	SDL_WindowFlags Flags = SDL_WINDOW_HIGH_PIXEL_DENSITY;

	// Maximized windows are created hidden so their normal geometry can be captured before showing
	if (Info.m_bHidden || StartupConcealment.m_bEnabled || Info.m_bMaximized)
		Flags |= SDL_WINDOW_HIDDEN;
	if (Info.m_bResizeable)
		Flags |= SDL_WINDOW_RESIZABLE;
	if (Info.m_pGpuContext != nullptr)
		Flags |= GetGpuWindowFlags(Info.m_pGpuContext);

	m_pGpuContext = Info.m_pGpuContext;
	m_bResizeContent = Info.m_bResizeContent;

	// Center the window if requested, or clamp saved position to visible display bounds
	bool bCentered = Info.m_bCentered;
	SDL_Rect WindowRect = { Info.m_Position.x, Info.m_Position.y, Info.m_Size.x, Info.m_Size.y };
	if (!bCentered)
	{
		SDL_Rect DisplayBounds;
		bool bOverlapsDisplay = false;
		if (FindBestDisplayBounds(WindowRect, DisplayBounds, bOverlapsDisplay))
		{
			if (bOverlapsDisplay)
				WindowRect = ClampWindowRect(WindowRect, DisplayBounds);
			else
				bCentered = true;
		}
	}

	// Create window
	SDL_PropertiesID WindowProperties = SDL_CreateProperties();
	SDL_SetStringProperty(WindowProperties, SDL_PROP_WINDOW_CREATE_TITLE_STRING, Info.m_Caption.GetPtr());
	SDL_SetNumberProperty(WindowProperties, SDL_PROP_WINDOW_CREATE_X_NUMBER, bCentered ? SDL_WINDOWPOS_CENTERED : WindowRect.x);
	SDL_SetNumberProperty(WindowProperties, SDL_PROP_WINDOW_CREATE_Y_NUMBER, bCentered ? SDL_WINDOWPOS_CENTERED : WindowRect.y);
	SDL_SetNumberProperty(WindowProperties, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, WindowRect.w);
	SDL_SetNumberProperty(WindowProperties, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, WindowRect.h);
	SDL_SetNumberProperty(WindowProperties, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER, Flags);
	SDL_SetBooleanProperty(WindowProperties, SDL_PROP_WINDOW_CREATE_MAXIMIZED_BOOLEAN, Info.m_bMaximized);

	m_pSDLWindow = SDL_CreateWindowWithProperties(WindowProperties);
	SDL_DestroyProperties(WindowProperties);

	if (StartupConcealment.m_bResetX11CompositorBypassHint)
		SDL_ResetHint(SDL_HINT_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR);

	if (m_pSDLWindow == nullptr)
	{
		const FString ErrorMessage = FStringFormat("[SDLApp] Failed to create SDL window with error message \"%s\"", SDL_GetError());

		FLog::Error("[SDLApp] %s", ErrorMessage.GetPtr());
		SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, Info.m_Caption.GetPtr(), ErrorMessage.GetPtr(), 0);

		return false;
	}

	SDL_SetPointerProperty(SDL_GetWindowProperties(m_pSDLWindow), "FWindow", this);

	// Clamp window size
	ClampWindowToDisplay(m_pSDLWindow);

	// Capture normal geometry before a maximized window is shown
	m_NormalPosition = GetPosition();
	m_NormalSize = GetSize();
	m_bTrackNormalGeometry = !Info.m_bMaximized;

	// Set icon
	m_Icon = Info.m_Icon;

	UpdateIcon();

	// Show window
	if (!Info.m_bHidden && (Info.m_bConcealUntilFirstPresent || Info.m_bMaximized))
		PrepareStartupVisibility(StartupConcealment.m_bEnabled);

	return true;
}

// ----------------------------------------------------------------
// Function:	OnEvent
// Description:	N/A
// ----------------------------------------------------------------
void FWindow_SDL::OnEvent(const SDL_WindowEvent& Event)
{
	switch (Event.type)
	{
	case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
		if (m_pCallbacks)
			m_pCallbacks->OnWindowClose(this);
		break;
	case SDL_EVENT_WINDOW_EXPOSED:
		if (m_pCallbacks)
			m_pCallbacks->OnWindowExposed(this);
		break;
	case SDL_EVENT_WINDOW_MOUSE_ENTER:
		m_bMouseFocus = true;
		break;
	case SDL_EVENT_WINDOW_MOUSE_LEAVE:
		m_bMouseFocus = false;
		break;
	case SDL_EVENT_WINDOW_FOCUS_GAINED:
		m_bKeyboardFocus = true;
		if (m_pCallbacks)
			m_pCallbacks->OnWindowFocusChanged(this, true);
		break;
	case SDL_EVENT_WINDOW_FOCUS_LOST:
		m_bKeyboardFocus = false;
		if (m_pCallbacks)
			m_pCallbacks->OnWindowFocusChanged(this, false);
		break;
	case SDL_EVENT_WINDOW_MAXIMIZED:
	case SDL_EVENT_WINDOW_MINIMIZED:
	case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
		m_bTrackNormalGeometry = false;
		break;
	case SDL_EVENT_WINDOW_RESTORED:
	case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
		m_bTrackNormalGeometry = true;
		break;
	case SDL_EVENT_WINDOW_MOVED:
		if (m_bTrackNormalGeometry)
			m_NormalPosition = ivec2(Event.data1, Event.data2);
		break;
	case SDL_EVENT_WINDOW_RESIZED:
		if (m_bTrackNormalGeometry)
			m_NormalSize = ivec2(Event.data1, Event.data2);
		// Fall through
	case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
		if (m_pCallbacks)
			m_pCallbacks->OnWindowResize(this, ivec2(Event.data1, Event.data2));
		break;
	case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
		UpdateIcon();
		break;
	}
}

// ----------------------------------------------------------------
// Function:	OnDropEvent
// Description:	N/A
// ----------------------------------------------------------------
void FWindow_SDL::OnDropEvent(const SDL_DropEvent& Event)
{
	if (m_pCallbacks && Event.data != nullptr)
	{
		const FString Data = Event.data;
		if (Event.type == SDL_EVENT_DROP_FILE)
		{
			if (FFileSystem::DirectoryExists(Data))
				m_pCallbacks->OnDropFile(this, FPath::ConstructDirectory(Data));
			else
				m_pCallbacks->OnDropFile(this, FPath::ConstructFilename(Data));
		}
		else if (Event.type == SDL_EVENT_DROP_TEXT)
		{
			m_pCallbacks->OnDropText(this, Data);
		}
	}
}

// ----------------------------------------------------------------
// Function:	UpdateIcon
// Description:	N/A
// ----------------------------------------------------------------
void FWindow_SDL::UpdateIcon()
{
	const int Size = FMath::RoundToInt32(32.0f * GetDisplayScale());
	const FBitmap* pBitmap = m_Icon.GetClosestBitmap(Size);
	if (pBitmap == nullptr)
		return;

	SDL_Surface* pSurface = SDL_CreateSurfaceFrom(
		pBitmap->GetWidth(),
		pBitmap->GetHeight(),
		SDL_PIXELFORMAT_RGBA32,
		const_cast<void*>(pBitmap->GetDataPtr()),
		pBitmap->GetPitch()
	);

	if (pSurface != nullptr)
	{
		SDL_SetWindowIcon(m_pSDLWindow, pSurface);
		SDL_DestroySurface(pSurface);
	}
}

// ----------------------------------------------------------------
// Function:	PrepareStartupVisibility
// Description:	Prepare window visibility during creation
// ----------------------------------------------------------------
void FWindow_SDL::PrepareStartupVisibility(bool bConceal)
{
	bool bWindowShown = false;

	if (bConceal)
	{
		if (!SetOpacity(0.0f))
		{
			FLog::Warning("[SDLApp] Window opacity unsupported, starting without concealment");
		}
		else
		{
			Show();

			bWindowShown = true;

			if (SDL_SyncWindow(m_pSDLWindow))
			{
				m_bConcealed = true;
			}
			else
			{
				FLog::Warning("[SDLApp] Failed to synchronize concealed window geometry, starting without concealment");

				if (!SetOpacity(1.0f))
				{
					// Keep concealed so Reveal retries after the first frame is presented
					m_bConcealed = true;
					FLog::Warning("[SDLApp] Failed to restore window opacity after synchronization failure");
				}
			}
		}
	}

	if (!bWindowShown)
	{
		Show();

		if (!SDL_SyncWindow(m_pSDLWindow))
			FLog::Warning("[SDLApp] Failed to synchronize window geometry during startup");
	}
}
