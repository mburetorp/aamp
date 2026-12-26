// ----------------------------------------------------------------
// File: base_sdl_platform.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <SDL3/SDL.h>
#include <framework/base/system/system.h>
#include <framework/base/container/path.h>
#include <framework/base/container/stringtools.h>
#include <framework/base/platform/filesystem.h>

// ----------------------------------------------------------------
// Function:	Initialize
// Description:	N/A
// ----------------------------------------------------------------
void FPlatform::Initialize()
{
	// Initialize SDL
	SDL_Init(0);

	// Log SDL version
	{
		constexpr int CompiledVersion = SDL_VERSION;
		const int RuntimeVersion = SDL_GetVersion();

		FLog::Info("[SDLApp] SDL version %d.%d.%d (runtime %d.%d.%d)",
			SDL_VERSIONNUM_MAJOR(CompiledVersion), SDL_VERSIONNUM_MINOR(CompiledVersion), SDL_VERSIONNUM_MICRO(CompiledVersion),
			SDL_VERSIONNUM_MAJOR(RuntimeVersion), SDL_VERSIONNUM_MINOR(RuntimeVersion), SDL_VERSIONNUM_MICRO(RuntimeVersion)
		);

		F_ASSERT_MSG(CompiledVersion == RuntimeVersion, "sdl3.dll version mismatch");
	}
}

// ----------------------------------------------------------------
// Function:	Initialize2
// Description:	N/A
// ----------------------------------------------------------------
void FPlatform::Initialize2(FSystemInfo* pSystemInfo)
{
	// Retrieve hardware thread count
	pSystemInfo->m_nHardwareThreads = SDL_GetNumLogicalCPUCores();

#if defined F_PLATFORM_MACOS
	// Finder starts an app bundle in the root directory instead of the data directory
	const char* pBasePath = SDL_GetBasePath();
	if (pBasePath != nullptr && FStringTools::MatchWildcards(pBasePath, "*.app/Contents/Resources/"))
		FFileSystem::SetCurrentDirectory(pBasePath);
#endif
}

// ----------------------------------------------------------------
// Function:	Finalize
// Description:	N/A
// ----------------------------------------------------------------
void FPlatform::Finalize()
{
	// Terminate SDL
	SDL_Quit();
}

// ----------------------------------------------------------------
// Function:	ThreadSleep
// Description:	N/A
// ----------------------------------------------------------------
void FPlatform::ThreadSleep(FDuration Duration)
{
	// A negative duration must not be cast to unsigned, which would sleep for centuries
	if (!Duration.IsNegative())
		SDL_DelayNS(Uint64(Duration.ToNanosecondsI64()));
}

// ----------------------------------------------------------------
// Function:	GetCallingThreadId
// Description:	N/A
// ----------------------------------------------------------------
FThreadId FPlatform::GetCallingThreadId()
{
	return SDL_GetCurrentThreadID();
}

// ----------------------------------------------------------------
// Function:	GetPerformanceCounter
// Description:	N/A
// ----------------------------------------------------------------
uint64 FPlatform::GetPerformanceCounter()
{
	return uint64(SDL_GetPerformanceCounter());
}

// ----------------------------------------------------------------
// Function:	GetPerformanceFrequency
// Description:	N/A
// ----------------------------------------------------------------
uint64 FPlatform::GetPerformanceFrequency()
{
	return uint64(SDL_GetPerformanceFrequency());
}

// ----------------------------------------------------------------
// Function:	GetLocalDateAndTime
// Description:	N/A
// ----------------------------------------------------------------
bool FPlatform::GetLocalDateAndTime(FDate& rDate, FTimeOfDay& rTimeOfDay)
{
	// A single sample feeds one conversion, so the date and the time of day cannot disagree
	SDL_Time Ticks;
	if (!SDL_GetCurrentTime(&Ticks))
		return false;

	SDL_DateTime DateTime;
	if (!SDL_TimeToDateTime(Ticks, &DateTime, true))
		return false;

	// Second is documented as 0-60 and can be 60 during a leap second, which a time of day does not represent
	const int32 Second = FMin(int32(DateTime.second), 59);
	const int32 Millisecond = int32(DateTime.nanosecond / 1000000);

	rDate = FDate::FromComponents(int32(DateTime.year), int32(DateTime.month), int32(DateTime.day));
	rTimeOfDay = FTimeOfDay::FromComponents(int32(DateTime.hour), int32(DateTime.minute), Second, Millisecond);

	return true;
}

// ----------------------------------------------------------------
// Function:	SetClipboardText
// Description:	N/A
// ----------------------------------------------------------------
void FPlatform::SetClipboardText(const FString& Text)
{
	SDL_SetClipboardText(Text.GetPtr());
}

// ----------------------------------------------------------------
// Function:	GetClipboardText
// Description:	N/A
// ----------------------------------------------------------------
FString FPlatform::GetClipboardText()
{
	return SDL_GetClipboardText();
}

// ----------------------------------------------------------------
// Function:	GetUserPreferenceDirectory
// Description:	N/A
// ----------------------------------------------------------------
FPath FPlatform::GetUserPreferenceDirectory(const FString& Organization, const FString& AppName)
{
	char* pPath = SDL_GetPrefPath(Organization.GetPtr(), AppName.GetPtr());
	if (pPath != nullptr)
	{
		const FPath Path = FPath::ConstructDirectory(pPath);
		SDL_free(pPath);
		return Path;
	}

	return FPath();
}
