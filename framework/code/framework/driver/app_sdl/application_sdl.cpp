// ----------------------------------------------------------------
// File: application_sdl.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <SDL3/SDL.h>
#include <framework/app/application.h>
#include <framework/base/system/system.h>
#include "inputdrv_sdl.h"
#include "window_sdl.h"

#if F_WITH_INPUTDRV_SDL
	F_CLASS_LINK(FInputDriver_SDL);
#endif

#if defined F_PLATFORM_WINDOWS || defined F_PLATFORM_MACOS
#	define WINDOW_RESIZE_HACK
#endif

static SDL_Cursor* g_aCursorCache[int(FSystemCursor::COUNT)] = {};

#if defined WINDOW_RESIZE_HACK
// ----------------------------------------------------------------
// Function:	SDLEventFilter
// Description:	N/A
// ----------------------------------------------------------------
static bool SDLEventFilter(void* pUserdata, SDL_Event* pEvent)
{
	if (pEvent->type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED)
	{
		FApplication* pApp = static_cast<FApplication*>(pUserdata);
		SDL_Window* pSDLWindow = SDL_GetWindowFromID(pEvent->window.windowID);
		FWindow_SDL* pWindow = (FWindow_SDL*)SDL_GetPointerProperty(SDL_GetWindowProperties(pSDLWindow), "FWindow", nullptr);

		const SDL_WindowFlags WindowFlags = SDL_GetWindowFlags(pSDLWindow);
		const bool bWindowHidden = (WindowFlags & SDL_WINDOW_HIDDEN) != 0;
		const bool bWindowInputFocus = (WindowFlags & SDL_WINDOW_INPUT_FOCUS) != 0;

		if (pApp->IsRunning() && pWindow != nullptr && pWindow->IsResizeContent() && !bWindowHidden && bWindowInputFocus)
		{
			// Handle window resize event immediately
			pWindow->OnEvent(pEvent->window);

			// Render window
			pApp->Render(pWindow, FStepInfo());
			pApp->WaitForPresent();

			// Skip event from further processing
			return 0;
		}
	}

	return 1;
}
#endif

// ----------------------------------------------------------------
// Function:	PlatformInitialize
// Description:	N/A
// ----------------------------------------------------------------
void FApplication::PlatformInitialize()
{
	// Init SDL video subsystem
	if (SDL_InitSubSystem(SDL_INIT_VIDEO) == false)
	{
		const FString ErrorMessage = FStringFormat("SDL_InitSubSystem(SDL_INIT_VIDEO) failed with error message '%s'", SDL_GetError());

		FLog::Error("[FApplication] %s", ErrorMessage.GetPtr());
		SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "FApplication", ErrorMessage.GetPtr(), 0);
	}

#if defined WINDOW_RESIZE_HACK
	SDL_SetEventFilter(SDLEventFilter, this);
#endif
}

// ----------------------------------------------------------------
// Function:	PlatformFinalize
// Description:	N/A
// ----------------------------------------------------------------
void FApplication::PlatformFinalize()
{
	for (int i = 0; i < int(FSystemCursor::COUNT); i++)
	{
		if (g_aCursorCache[i])
			SDL_DestroyCursor(g_aCursorCache[i]);
	}

	SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

// ----------------------------------------------------------------
// Function:	SetCursor
// Description:	N/A
// ----------------------------------------------------------------
void FApplication::SetCursor(FSystemCursor Cursor)
{
	if (m_CurrentCursor == Cursor)
		return;

	m_CurrentCursor = Cursor;

	constexpr SDL_SystemCursor aSDLCursors[int(FSystemCursor::COUNT)] =
	{
		SDL_SYSTEM_CURSOR_DEFAULT,
		SDL_SYSTEM_CURSOR_TEXT,
		SDL_SYSTEM_CURSOR_CROSSHAIR,
		SDL_SYSTEM_CURSOR_POINTER,
		SDL_SYSTEM_CURSOR_NS_RESIZE,
		SDL_SYSTEM_CURSOR_EW_RESIZE,
		SDL_SYSTEM_CURSOR_NESW_RESIZE,
		SDL_SYSTEM_CURSOR_NWSE_RESIZE,
		SDL_SYSTEM_CURSOR_MOVE,
		SDL_SYSTEM_CURSOR_WAIT,
		SDL_SYSTEM_CURSOR_NOT_ALLOWED,
	};

	const int iCursor = int(Cursor);
	if (g_aCursorCache[iCursor] == nullptr)
		g_aCursorCache[iCursor] = SDL_CreateSystemCursor(aSDLCursors[iCursor]);

	SDL_SetCursor(g_aCursorCache[iCursor]);
}

// ----------------------------------------------------------------
// Function:	Initialize
// Description:	N/A
// ----------------------------------------------------------------
int FApplication::Initialize(int /*nArgs*/, const char** /*ppArgs*/, LOptions Options)
{
	if (Options.m_bAllowScreenSaver)
		SDL_EnableScreenSaver();

	// Create input driver
	FSharedPtr<FInputDriver> InputDrv = FClassFactory::Create("InputDrv");
	if (InputDrv == nullptr || InputDrv->Install(Options.m_InputInstallFlags) == false)
	{
		if (InputDrv != nullptr)
			FLog::Error("Failed to install input driver '%s'", InputDrv->GetClassName());

		return 1;
	}

	m_InputDrv = InputDrv;

	return 0;
}

// ----------------------------------------------------------------
// Function:	Finalize
// Description:	N/A
// ----------------------------------------------------------------
void FApplication::Finalize()
{
	if (m_InputDrv)
	{
		m_InputDrv->Uninstall();
		m_InputDrv.Reset();
	}
}

// ----------------------------------------------------------------
// Function:	Update
// Description:	N/A
// ----------------------------------------------------------------
void FApplication::Update(const FStepInfo&)
{
	SDL_Event Event;
	FInputDriver_SDL* pInputDrv = FSafeCast<FInputDriver_SDL>(m_InputDrv.GetPtr());

	while (SDL_PollEvent(&Event))
	{
		if (Event.type == SDL_EVENT_QUIT || Event.type == SDL_EVENT_TERMINATING)
		{
			Terminate(0);
		}
		else if (Event.type >= SDL_EVENT_WINDOW_FIRST && Event.type <= SDL_EVENT_WINDOW_LAST)
		{
			SDL_Window* pSDLWindow = SDL_GetWindowFromID(Event.window.windowID);
			FWindow_SDL* pWindow = (FWindow_SDL*)SDL_GetPointerProperty(SDL_GetWindowProperties(pSDLWindow), "FWindow", nullptr);
			if (pWindow)
				pWindow->OnEvent(Event.window);
		}
		else if (Event.type >= SDL_EVENT_DROP_FILE && Event.type <= SDL_EVENT_DROP_POSITION)
		{
			SDL_Window* pSDLWindow = SDL_GetWindowFromID(Event.drop.windowID);
			FWindow_SDL* pWindow = (FWindow_SDL*)SDL_GetPointerProperty(SDL_GetWindowProperties(pSDLWindow), "FWindow", nullptr);
			if (pWindow)
				pWindow->OnDropEvent(Event.drop);
		}
		else
		{
			// Feed input driver
			pInputDrv->HandleSDLEvent(Event);
		}
	}
}

// ----------------------------------------------------------------
// Function:	CreateWindow
// Description:	N/A
// ----------------------------------------------------------------
FSharedPtr<FWindow> FApplication::CreateWindow(const FWindowDesc& Info)
{
	FSharedPtr<FWindow_SDL> Window(new FWindow_SDL);
	if (Window->Create(Info))
	{
		m_Windows.PushBack(Window);
		return Window;
	}

	return nullptr;
}

// ----------------------------------------------------------------
// Function:	CreateWindow
// Description:	N/A
// ----------------------------------------------------------------
FSharedPtr<FWindow> FApplication::GetWindowFromHandle(int hWindow) const
{
	SDL_Window* pSDLWindow = SDL_GetWindowFromID(hWindow);
	FWindow* pWindow = (FWindow*)SDL_GetPointerProperty(SDL_GetWindowProperties(pSDLWindow), "FWindow", nullptr);
	if (pWindow)
		return pWindow->GetThis();

	return nullptr;
}

// ----------------------------------------------------------------
// Function:	GetDisplayCount
// Description:	N/A
// ----------------------------------------------------------------
int FApplication::GetDisplayCount() const
{
	int nDisplays = 0;
	SDL_GetDisplays(&nDisplays);
	return nDisplays;
}

// ----------------------------------------------------------------
// Function:	GetDisplayProperties
// Description:	N/A
// ----------------------------------------------------------------
FApplication::LDisplayProperties FApplication::GetDisplayProperties(int iDisplay) const
{
	LDisplayProperties Properties{};

	int nDisplays = 0;
	SDL_DisplayID* pDisplayIDs = SDL_GetDisplays(&nDisplays);

	if (F_VERIFY(iDisplay < nDisplays))
	{
		const SDL_DisplayMode* pDisplayMode = SDL_GetDesktopDisplayMode(pDisplayIDs[iDisplay]);
		if (pDisplayMode)
		{
			Properties.m_Resolution = ivec2(pDisplayMode->w, pDisplayMode->h);
			Properties.m_RefreshRate = pDisplayMode->refresh_rate;
		}
	}

	return Properties;
}
