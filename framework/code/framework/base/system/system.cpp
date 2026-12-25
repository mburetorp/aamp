// ----------------------------------------------------------------
// File: system.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <atomic>
#include <cstdio>
#include <framework/base/io/filestream.h>
#include <framework/base/log/filelogger.h>
#include <framework/base/container/path.h>
#include "system.h"

F_ASSERT_STATIC(sizeof(float32) == 4);
F_ASSERT_STATIC(sizeof(float64) == 8);
F_ASSERT_STATIC(sizeof(int8) == 1);
F_ASSERT_STATIC(sizeof(int16) == 2);
F_ASSERT_STATIC(sizeof(int32) == 4);
F_ASSERT_STATIC(sizeof(int64) == 8);
F_ASSERT_STATIC(sizeof(uint8) == 1);
F_ASSERT_STATIC(sizeof(uint16) == 2);
F_ASSERT_STATIC(sizeof(uint32) == 4);
F_ASSERT_STATIC(sizeof(uint64) == 8);
F_ASSERT_STATIC(sizeof(pint) == sizeof(void*));
F_ASSERT_STATIC(sizeof(puint) == sizeof(void*));
F_ASSERT_STATIC(sizeof(float32) == 4);
F_ASSERT_STATIC(sizeof(float64) == 8);

#ifdef F_COMPILER_CL
#	pragma warning(push)
#	pragma warning(disable : 4073)
#	pragma init_seg(lib)
#	pragma warning(pop)
	static FSystem g_System;
#else
	static FSystem g_System __attribute__ ((init_priority (101)));
#endif

// Constant initialized so a signal arriving before dynamic initialization still has a valid flag to write
static constinit std::atomic<bool> g_bBreakRequested = false;

// Application identity set by F_APPLICATION_IDENTITY
static constinit const char* g_pApplicationOrganization = nullptr;
static constinit const char* g_pApplicationName = nullptr;

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// ----------------------------------------------------------------
// Function:	FApplicationIdentity
// Description:	N/A
// ----------------------------------------------------------------
FApplicationIdentity::FApplicationIdentity(const char* pOrganization, const char* pName)
{
	F_ASSERT(pOrganization != nullptr && pName != nullptr && pName[0] != '\0');
	F_ASSERT_MSG(g_pApplicationName == nullptr, "F_APPLICATION_IDENTITY is used more than once");

	g_pApplicationOrganization = pOrganization;
	g_pApplicationName = pName;
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// ----------------------------------------------------------------
// Function:	FSystem
// Description:	N/A
// ----------------------------------------------------------------
FSystem::FSystem()
{
	// Default to unbuffered stdout
	// Stdout in some cases defaults to fully buffered which is just confusing, especially during debugging or crashes
	// On the other hand line buffering makes no sense since almost all prints contain newlines so we might as well disable it
	setvbuf(stdout, NULL, _IONBF, BUFSIZ);

	// First attempt to initialize platform layer
	FPlatform::Initialize();

	// Alloc system info struct from heap so we can destruct in order
	m_SystemInfo.Reset(new FSystemInfo);

	// Get main thread handle
	m_MainThreadId = FPlatform::GetCallingThreadId();

	// Create mutex after system initialization
	m_MessageMutex.Reset(new FMutex);

	// Second attempt to initialize platform layer, we can now do memory heap allocations
	FPlatform::Initialize2(m_SystemInfo.GetPtr());

	// Third attempt to initialize platform layer
	FPlatform::Initialize3();
}

// ----------------------------------------------------------------
// Function:	~FSystem
// Description:	N/A
// ----------------------------------------------------------------
FSystem::~FSystem()
{
	F_ASSERT(m_Subsystems.GetNum() == 0);

	m_MessageMutex.Reset();
	m_SystemInfo.Reset();
	m_Subsystems.ClearAndDeallocate();

	FPlatform::Finalize();
	FPlatform::Finalize2();
}

// ----------------------------------------------------------------
// Function:	AddSubsystem
// Description:	N/A
// ----------------------------------------------------------------
void FSystem::AddSubsystem(FSubsystem* pSubsystem)
{
	F_ASSERT(m_Subsystems.Find(pSubsystem).IsInvalid());
	m_Subsystems.PushBack(pSubsystem);
}

// ----------------------------------------------------------------
// Function:	RemoveSubsystem
// Description:	N/A
// ----------------------------------------------------------------
void FSystem::RemoveSubsystem(FSubsystem* pSubsystem)
{
	m_Subsystems.RemoveSwap(pSubsystem);
}

// ----------------------------------------------------------------
// Function:	BroadcastMessage
// Description:	N/A
// ----------------------------------------------------------------
void FSystem::BroadcastMessage(const FSystemMessage& Msg)
{
	F_CRITICAL_SECTION_SCOPE(*m_MessageMutex);

	for (int i = 0; i < m_Subsystems.GetNum(); i++)
		m_Subsystems[i]->OnSystemMessage(Msg);
}

// ----------------------------------------------------------------
// Function:	Update
// Description:	N/A
// ----------------------------------------------------------------
void FSystem::Update(const FStepInfo& StepInfo)
{
	for (int i = 0; i < m_Subsystems.GetNum(); i++)
		m_Subsystems[i]->OnSystemUpdate(StepInfo);
}

// ----------------------------------------------------------------
// Function:	GetInstance
// Description:	N/A
// ----------------------------------------------------------------
FSystem& FSystem::GetInstance()
{
	return g_System;
}

// ----------------------------------------------------------------
// Function:	RequestBreak
// Description:	N/A
// ----------------------------------------------------------------
void FSystem::RequestBreak()
{
	g_bBreakRequested.store(true, std::memory_order_relaxed);

	GetInstance().BroadcastMessage({ FSystemMessage::BREAK, {} });
}

// ----------------------------------------------------------------
// Function:	IsBreakRequested
// Description:	N/A
// ----------------------------------------------------------------
bool FSystem::IsBreakRequested()
{
	return g_bBreakRequested.load(std::memory_order_relaxed);
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// ----------------------------------------------------------------
// Function:	Lock
// Description:	N/A
// ----------------------------------------------------------------
void FSpinLock::Lock() const
{
	while (!TryLock())
		FPlatform::ThreadYield();
}

// ----------------------------------------------------------------
// Function:	TryLock
// Description:	N/A
// ----------------------------------------------------------------
bool FSpinLock::TryLock() const
{
	int Expected = 0;
	return m_Lock.compare_exchange_strong(Expected, 1, std::memory_order_acquire);
}

// ----------------------------------------------------------------
// Function:	Unlock
// Description:	N/A
// ----------------------------------------------------------------
void FSpinLock::Unlock() const
{
	m_Lock.store(0, std::memory_order_release);
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// ----------------------------------------------------------------
// Function:	LogProcessStartupInfo
// Description:	N/A
// ----------------------------------------------------------------
static void LogProcessStartupInfo(int nArgs, const char** ppArgs, const FPath& LogPath)
{
	const FPath& WorkingDirectory = FFileSystem::GetCurrentDirectory();
	const FString Arguments = FPlatform::GetProcessArguments(nArgs, ppArgs);

	FLog::Info("Process executable: '%s'", ppArgs[0]);
	FLog::Info("Process command arguments: %s", Arguments.GetPtr());
	FLog::Info("Process working directory: '%s'", WorkingDirectory.GetPtr());
	if (!LogPath.IsEmpty())
		FLog::Info("Process log file: '%s'", LogPath.GetPtr());
}

// ----------------------------------------------------------------
// Function:	OpenFileLogger
// Description:	N/A
// ----------------------------------------------------------------
static bool OpenFileLogger(FFileLogger& rFileLogger, const char* pExecutable, FPath& rLogPath)
{
	const FPath ExecutablePath = FPath::ConstructFilename(pExecutable);

#ifdef F_RELEASE
	const FSystemInfo& SystemInfo = FSystem::GetInstance().GetInfo();
	if (SystemInfo.m_ApplicationName.IsNonEmpty())
	{
		const FPath SaveDirectory = FPlatform::GetUserPreferenceDirectory(SystemInfo.m_ApplicationOrganization, SystemInfo.m_ApplicationName);
		if (!SaveDirectory.IsEmpty() && (FFileSystem::DirectoryExists(SaveDirectory) || SaveDirectory.CreateDirectoriesOnDisk()))
		{
			rLogPath = SaveDirectory + ExecutablePath.GetFilename();
			rLogPath.SetFileExtension("log");
			if (rFileLogger.Open(rLogPath))
				return true;
		}
	}
#endif

	// Fall back to executable directory
	rLogPath = ExecutablePath;
	rLogPath.SetFileExtension("log");

	return rFileLogger.Open(rLogPath);
}

// ----------------------------------------------------------------
// Function:	main
// Description:	N/A
// ----------------------------------------------------------------
int main(int nArgs, const char** ppArgs)
{
	extern int FMain(int nArgs, const char** ppArgs);

	// Initialize thread
	FCpu::Thread::DefaultInit();

	// Update executable path
	FSystemInfo& rSystemInfo = const_cast<FSystemInfo&>(FSystem::GetInstance().GetInfo());
	rSystemInfo.m_ExeDirectoryPath = FPath::ConstructFilename(ppArgs[0]).GetDirectories();

	// Set application identity
	if (g_pApplicationName != nullptr)
	{
		rSystemInfo.m_ApplicationOrganization = g_pApplicationOrganization;
		rSystemInfo.m_ApplicationName = g_pApplicationName;
	}

	// Set platform string
#if defined F_PLATFORM_WINDOWS
	rSystemInfo.m_PlatformString += "Windows";
#elif defined F_PLATFORM_LINUX
	rSystemInfo.m_PlatformString += "Linux";
#elif defined F_PLATFORM_FREEBSD
	rSystemInfo.m_PlatformString += "FreeBSD";
#elif defined F_PLATFORM_MACOS
	rSystemInfo.m_PlatformString += "macOS";
#else
	F_BREAKPOINT;
#endif

#if defined F_CPU_ARCH_X86
#	if defined F_CPU_FEATURE_32BIT
		rSystemInfo.m_PlatformString += ", x86";
#	elif defined F_CPU_FEATURE_64BIT
		rSystemInfo.m_PlatformString += ", x86-64";
#	else
		F_BREAKPOINT;
#	endif
#elif defined F_CPU_ARCH_ARM
#	if defined F_CPU_FEATURE_32BIT
		rSystemInfo.m_PlatformString += ", ARM 32-bit";
#	elif defined F_CPU_FEATURE_64BIT
		rSystemInfo.m_PlatformString += ", ARM 64-bit";
#	else
		F_BREAKPOINT;
#	endif
#else
	F_BREAKPOINT;
#endif

#if defined F_CPU_ENDIAN_LITTLE
	rSystemInfo.m_PlatformString += ", LE";
#elif defined F_CPU_ENDIAN_BIG
	rSystemInfo.m_PlatformString += ", BE";
#else
	F_BREAKPOINT;
#endif

#if defined F_DEBUG
	rSystemInfo.m_DefinesUsed += "F_DEBUG ";
#endif
#if defined F_RELEASE
	rSystemInfo.m_DefinesUsed += "F_RELEASE ";
#endif
#if defined F_PROFILE
	rSystemInfo.m_DefinesUsed += "F_PROFILE ";
#endif
#if defined F_ANALYSE
	rSystemInfo.m_DefinesUsed += "F_ANALYSE ";
#endif
#if defined F_ENABLE_ASSERT
	rSystemInfo.m_DefinesUsed += "F_ENABLE_ASSERT ";
#endif
#if defined F_COMPILER_CL
	rSystemInfo.m_DefinesUsed += "F_COMPILER_CL ";
#endif
#if defined F_COMPILER_CLANG
	rSystemInfo.m_DefinesUsed += "F_COMPILER_CLANG ";
#endif
#if defined F_COMPILER_GCC
	rSystemInfo.m_DefinesUsed += "F_COMPILER_GCC ";
#endif

	// Create file logger
	FPath LogPath;
	FFileLogger FileLogger;
	const bool bFileLoggerInstalled = OpenFileLogger(FileLogger, ppArgs[0], LogPath);
	if (bFileLoggerInstalled)
		FLog::AddLogger(&FileLogger);
	else
		LogPath.Clear();

	// Log startup information
	LogProcessStartupInfo(nArgs, ppArgs, LogPath);

	// Call main
	const int ExitCode = FMain(nArgs, ppArgs);

	if (bFileLoggerInstalled)
		FLog::RemoveLogger(&FileLogger);

	return ExitCode;
}
