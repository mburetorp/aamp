// ----------------------------------------------------------------
// File: base_posix_platform.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#if defined F_PLATFORM_POSIX

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <sys/signal.h>
#include <unistd.h>
#if defined F_PLATFORM_FREEBSD
#	include <libutil.h>
#	include <sys/user.h>
#elif defined F_PLATFORM_MACOS
#	include <mach/mach.h>
#endif
#include <framework/base/system/system.h>
#include <framework/base/container/path.h>
#include <framework/base/container/stringtools.h>
#include <framework/base/concurrency/mutex.h>

extern void InstallCrashHandler();
static void InstallSignalCallbacks();

// ----------------------------------------------------------------
// Function:	GetProcessCPUUsage
// Description:	Returns process CPU usage normalized to online processor count
// ----------------------------------------------------------------
static int GetProcessCPUUsage()
{
	static timespec PreviousWallTime{};
	static timespec PreviousCPUTime{};

	timespec WallTime;
	timespec CPUTime;
	if (clock_gettime(CLOCK_MONOTONIC, &WallTime) != 0 || clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &CPUTime) != 0)
		return -1;

	if (PreviousWallTime.tv_sec == 0 && PreviousWallTime.tv_nsec == 0)
	{
		PreviousWallTime = WallTime;
		PreviousCPUTime = CPUTime;
		return -1;
	}

	const double WallSeconds = double(WallTime.tv_sec - PreviousWallTime.tv_sec) + double(WallTime.tv_nsec - PreviousWallTime.tv_nsec) * 1e-9;
	const double CPUSeconds = double(CPUTime.tv_sec - PreviousCPUTime.tv_sec) + double(CPUTime.tv_nsec - PreviousCPUTime.tv_nsec) * 1e-9;
	PreviousWallTime = WallTime;
	PreviousCPUTime = CPUTime;

	const long nProcessors = sysconf(_SC_NPROCESSORS_ONLN);
	if (WallSeconds <= 0.0 || nProcessors <= 0)
		return -1;

	return int(CPUSeconds * 100.0 / (WallSeconds * nProcessors));
}

#if defined F_PLATFORM_LINUX
// ----------------------------------------------------------------
// Function:	GetPrivateMemoryUsageKB
// Description:	Returns private resident memory from procfs
// ----------------------------------------------------------------
static int GetPrivateMemoryUsageKB()
{
	constexpr int PRIVATE_CLEAN_PREFIX_LENGTH = sizeof("Private_Clean:") - 1;
	constexpr int PRIVATE_DIRTY_PREFIX_LENGTH = sizeof("Private_Dirty:") - 1;

	FILE* pFile = std::fopen("/proc/self/smaps_rollup", "r");
	if (pFile == nullptr)
		pFile = std::fopen("/proc/self/smaps", "r");
	if (pFile == nullptr)
		return -1;

	int nPrivateMemoryKB = 0;
	char aLine[256];
	while (std::fgets(aLine, sizeof(aLine), pFile) != nullptr)
	{
		int nMemoryKB = 0;
		if ((std::strncmp(aLine, "Private_Clean:", PRIVATE_CLEAN_PREFIX_LENGTH) == 0 || std::strncmp(aLine, "Private_Dirty:", PRIVATE_DIRTY_PREFIX_LENGTH) == 0) && std::sscanf(aLine + PRIVATE_CLEAN_PREFIX_LENGTH, "%d", &nMemoryKB) == 1)
			nPrivateMemoryKB += nMemoryKB;
	}

	std::fclose(pFile);
	return nPrivateMemoryKB;
}
#elif defined F_PLATFORM_FREEBSD
// ----------------------------------------------------------------
// Function:	GetPrivateMemoryUsageKB
// Description:	Returns private resident memory from the process VM map
// ----------------------------------------------------------------
static int GetPrivateMemoryUsageKB()
{
	int nEntries = 0;
	struct kinfo_vmentry* pEntries = kinfo_getvmmap(getpid(), &nEntries);
	if (pEntries == nullptr)
		return -1;

	const long PageSize = sysconf(_SC_PAGESIZE);
	if (PageSize <= 0)
	{
		std::free(pEntries);
		return -1;
	}

	int64 nPrivatePages = 0;
	for (int iEntry = 0; iEntry < nEntries; iEntry++)
		nPrivatePages += pEntries[iEntry].kve_private_resident;

	std::free(pEntries);
	return int(nPrivatePages * PageSize / 1024);
}
#elif defined F_PLATFORM_MACOS
// ----------------------------------------------------------------
// Function:	GetPrivateMemoryUsageKB
// Description:	N/A
// ----------------------------------------------------------------
static int GetPrivateMemoryUsageKB()
{
	task_vm_info_data_t Info{};
	mach_msg_type_number_t nInfo = TASK_VM_INFO_COUNT;
	if (task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&Info), &nInfo) != KERN_SUCCESS)
		return -1;

	return int(Info.phys_footprint / 1024);
}
#endif

// ----------------------------------------------------------------
// Function:	SignalCallback_Break
// Description:	N/A
// ----------------------------------------------------------------
static void SignalCallback_Break(int)
{
	// Reset
	InstallSignalCallbacks();

	// Signal
	FSystem::RequestBreak();
}

// ----------------------------------------------------------------
// Function:	InstallSignalCallbacks
// Description:	N/A
// ----------------------------------------------------------------
static void InstallSignalCallbacks()
{
	signal(SIGHUP, SignalCallback_Break);
	signal(SIGINT, SignalCallback_Break);
	signal(SIGTERM, SignalCallback_Break);
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// ----------------------------------------------------------------
// Function:	Initialize3
// Description:	N/A
// ----------------------------------------------------------------
void FPlatform::Initialize3()
{
	InstallSignalCallbacks();
	InstallCrashHandler();
}

// ----------------------------------------------------------------
// Function:	Finalize2
// Description:	N/A
// ----------------------------------------------------------------
void FPlatform::Finalize2()
{
}

// ----------------------------------------------------------------
// Function:	Trace
// Description:	N/A
// ----------------------------------------------------------------
void FPlatform::Trace(const char* pMessage)
{
	// Write to stdout
	std::fputs(pMessage, stdout);
}

// ----------------------------------------------------------------
// Function:	Trace
// Description:	N/A
// ----------------------------------------------------------------
void FPlatform::Trace(const char* pMessage, int Length)
{
	// Write to stdout
	std::fwrite(pMessage, 1, Length, stdout);
}

// ----------------------------------------------------------------
// Function:	GetProcessInfo
// Description:	N/A
// ----------------------------------------------------------------
FProcessInfo FPlatform::GetProcessInfo()
{
	static FProcessInfo ProcessInfo;
	static timespec LastSampleTime{};
	static FMutex ProcessInfoMutex;
	F_CRITICAL_SECTION_SCOPE(ProcessInfoMutex);

	timespec CurrentTime;
	if (clock_gettime(CLOCK_MONOTONIC, &CurrentTime) != 0)
		return ProcessInfo;

	const double ElapsedSeconds = double(CurrentTime.tv_sec - LastSampleTime.tv_sec) + double(CurrentTime.tv_nsec - LastSampleTime.tv_nsec) * 1e-9;
	if (LastSampleTime.tv_sec == 0 || ElapsedSeconds >= 1.0)
	{
		ProcessInfo.m_CPUUsage = GetProcessCPUUsage();
		ProcessInfo.m_PrivateMemoryUsageKB = GetPrivateMemoryUsageKB();
		LastSampleTime = CurrentTime;
	}

	return ProcessInfo;
}

// ----------------------------------------------------------------
// Function:	RequiresQuotes
// Description:	N/A
// ----------------------------------------------------------------
static bool RequiresQuotes(char Char)
{
	if (FStringTools::IsAlphanumeric(Char))
		return false;

	switch (Char)
	{
		case '_':
		case '-':
		case '.':
		case ',':
		case ':':
		case '=':
		case '+':
		case '@':
		case '/':
		case '%':
			return false;
		default:
			return true;
	}
}

// ----------------------------------------------------------------
// Function:	GetProcessArguments
// Description:	Format arguments for copy and paste into the host command line
// ----------------------------------------------------------------
FString FPlatform::GetProcessArguments(int nArgs, const char** ppArgs)
{
	FString Arguments;
	for (int i = 1; i < nArgs; i++)
	{
		if (i > 1)
			Arguments += ' ';

		const char* pArg = ppArgs[i];

		// Quote only when needed, so the logged line resembles what was typed
		bool bBare = *pArg != 0;
		for (const char* pChar = pArg; bBare && *pChar != 0; pChar++)
			bBare = !RequiresQuotes(*pChar);

		if (bBare)
		{
			Arguments += pArg;
			continue;
		}

		Arguments += '\'';

		for (const char* pChar = pArg; *pChar != 0; pChar++)
		{
			if (*pChar == '\'')
			{
				Arguments += '\'';
				Arguments += '\\';
				Arguments += '\'';
				Arguments += '\'';
			}
			else
			{
				Arguments += *pChar;
			}
		}

		Arguments += '\'';
	}

	return Arguments;
}

// ----------------------------------------------------------------
// Function:	IsDebuggerPresent
// Description:	N/A
// ----------------------------------------------------------------
bool FPlatform::IsDebuggerPresent()
{
#ifdef F_RELEASE
	return false;
#else
	return true;
#endif
}

// ----------------------------------------------------------------
// Function:	GetUserPreferenceDirectoryNative
// Description:	N/A
// ----------------------------------------------------------------
FPath FPlatform::GetUserPreferenceDirectoryNative(const FString& Organization, const FString& AppName)
{
	const FString SubPath = Organization.IsEmpty() ? AppName : FStringFormat("%s/%s", Organization.GetPtr(), AppName.GetPtr());
	const char* pXdgDataHome = getenv("XDG_DATA_HOME");
	const char* pHome = getenv("HOME");
	if (pXdgDataHome != nullptr && *pXdgDataHome != '\0')
		return FPath::ConstructDirectory(FStringFormat("%s/%s/", pXdgDataHome, SubPath.GetPtr()));
	return FPath::ConstructDirectory(FStringFormat("%s/.local/share/%s/", pHome ? pHome : ".", SubPath.GetPtr()));
}

#endif
