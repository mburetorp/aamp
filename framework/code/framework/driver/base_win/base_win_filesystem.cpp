// ----------------------------------------------------------------
// File: base_win_filesystem.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#ifdef F_PLATFORM_WINDOWS

#include <framework/base/platform/fileinfo.h>
#include <framework/base/platform/filesystem.h>
#include <framework/base/container/path.h>
#include <framework/base/hash/hash.h>

#include "windows_h_pre.h"
#include <Windows.h>
#include "windows_h_post.h"

#undef GetCurrentDirectory
#undef SetCurrentDirectory

// ----------------------------------------------------------------
// Function:	IsFileInUseError
// Description:	N/A
// ----------------------------------------------------------------
static bool IsFileInUseError(DWORD Error)
{
	return Error == ERROR_ACCESS_DENIED || Error == ERROR_SHARING_VIOLATION;
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// ----------------------------------------------------------------
// Function:	Walk
// Description:	N/A
// ----------------------------------------------------------------
bool FFileSystem::Walk(const FString& Directory, const FString& Pattern, bool bRecursive, FFileSystemWalker& rWalker)
{
	const FPath BasePath = FPath::ConstructDirectory(Directory);
	FPath PatternPath = FPath::ConstructAuto(Pattern);
	FPath PatternFilename = PatternPath.GetFilename();
	FPath FullPathAndPattern = BasePath + PatternPath;
	PatternPath.StripFilename();

	const FPath FullPath = FullPathAndPattern.GetDirectories();

	WIN32_FIND_DATA File;

	// Find files
	{
		if (FullPathAndPattern.IsDirectoryPath())
			FullPathAndPattern.SetFilename("*");

		const HANDLE hHandle = FindFirstFileA(FullPathAndPattern.GetPtr(), &File);

		if (hHandle != INVALID_HANDLE_VALUE) do
		{
			if (File.cFileName[0] == '.' || (File.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
				continue;

			const FPath FilePath = PatternPath + FPath::ConstructFilename(File.cFileName);
			rWalker.OnWalkFile(BasePath, FilePath);
		}
		while (FindNextFileA(hHandle, &File));

		FindClose(hHandle);
	}

	// Find directories
	{
		FullPathAndPattern.SetFilename("*");

		const HANDLE hHandle = FindFirstFileA(FullPathAndPattern.GetPtr(), &File);

		if (hHandle != INVALID_HANDLE_VALUE) do
		{
			if (File.cFileName[0] == '\0' || File.cFileName[0] == '.' || !(File.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
				continue;

			const FPath DirectoryPath = PatternPath + FPath::ConstructDirectory(File.cFileName);

			rWalker.OnEnterDirectory(BasePath, DirectoryPath);

			if (bRecursive)
			{
				FPath NewPattern = DirectoryPath;
				NewPattern.SetFilename(PatternFilename);
				FFileSystem::Walk(BasePath, NewPattern, true, rWalker);
			}

			rWalker.OnLeaveDirectory(BasePath, DirectoryPath);
		}
		while (FindNextFileA(hHandle, &File));

		FindClose(hHandle);
	}

	return true;
}

// ----------------------------------------------------------------
// Function:	CopyFile
// Description:	N/A
// ----------------------------------------------------------------
bool FFileSystem::CopyFile(const FString& SourceFile, const FString& DestinationFile)
{
	return CopyFileA(SourceFile.GetPtr(), DestinationFile.GetPtr(), false) != 0;
}

// ----------------------------------------------------------------
// Function:	RenameFile
// Description:	N/A
// ----------------------------------------------------------------
bool FFileSystem::RenameFile(const FString& OldFile, const FString& NewFile)
{
	bool bRenamed = MoveFileExA(OldFile.GetPtr(), NewFile.GetPtr(), MOVEFILE_REPLACE_EXISTING) != 0;

	// Retry needed in Windows since AV software can block this sporadically
	constexpr int MAX_RETRIES = 10;
	for (int i = 0; i < MAX_RETRIES && !bRenamed && IsFileInUseError(GetLastError()); i++)
	{
		Sleep(10);
		bRenamed = MoveFileExA(OldFile.GetPtr(), NewFile.GetPtr(), MOVEFILE_REPLACE_EXISTING) != 0;
	}

	return bRenamed;
}

// ----------------------------------------------------------------
// Function:	CreateDirectory
// Description:	N/A
// ----------------------------------------------------------------
bool FFileSystem::CreateDirectory(const FString& Directory)
{
	return CreateDirectoryA(Directory.GetPtr(), nullptr) != 0;
}

// ----------------------------------------------------------------
// Function:	DeleteDirectory
// Description:	N/A
// ----------------------------------------------------------------
bool FFileSystem::DeleteDirectory(const FString& Directory)
{
	return RemoveDirectoryA(Directory.GetPtr()) != 0;
}

// ----------------------------------------------------------------
// Function:	SetCurrentDirectory
// Description:	N/A
// ----------------------------------------------------------------
bool FFileSystem::SetCurrentDirectory(const FString& Path)
{
	return SetCurrentDirectoryA(Path.GetPtr()) != 0;
}

// ----------------------------------------------------------------
// Function:	GetCurrentDirectory
// Description:	N/A
// ----------------------------------------------------------------
FPath FFileSystem::GetCurrentDirectory()
{
	const DWORD nRequired = GetCurrentDirectoryA(0, nullptr);
	if (nRequired == 0)
		return FPath();

	FString WorkingDirectory;
	WorkingDirectory.SetLength(int(nRequired) - 1);
	const DWORD nWritten = GetCurrentDirectoryA(nRequired, WorkingDirectory.GetPtr());
	if (nWritten == 0 || nWritten >= nRequired)
		return FPath();

	return FPath::ConstructDirectory(WorkingDirectory);
}

// ----------------------------------------------------------------
// Function:	TouchFile
// Description:	N/A
// ----------------------------------------------------------------
bool FFileSystem::TouchFile(const FString& File, bool bAllowCreate)
{
	const HANDLE hFile = CreateFile(
		File.GetPtr(),
		GENERIC_READ | GENERIC_WRITE,
		FILE_SHARE_WRITE | FILE_SHARE_READ | FILE_SHARE_DELETE,
		NULL,
		bAllowCreate ? OPEN_ALWAYS : OPEN_EXISTING,
		FILE_ATTRIBUTE_NORMAL,
		NULL
	);

	if (hFile == INVALID_HANDLE_VALUE)
		return false;

	FILETIME FileTime;
	SYSTEMTIME SystemTime;
	GetSystemTime(&SystemTime);

	const bool bSuccess =
		SystemTimeToFileTime(&SystemTime, &FileTime) != 0 &&
		SetFileTime(hFile, nullptr, nullptr, &FileTime) != 0;
	const bool bClosed = CloseHandle(hFile) != 0;
	return bSuccess && bClosed;
}

// ----------------------------------------------------------------
// Function:	GetFileInfo
// Description:	N/A
// ----------------------------------------------------------------
bool FFileSystem::GetFileInfo(const FString& Filename, FFileInfo& rInfo)
{
	WIN32_FILE_ATTRIBUTE_DATA Data;
	if (GetFileAttributesExA(Filename.GetPtr(), GetFileExInfoStandard, &Data) == 0)
		return false;

	rInfo.m_Type = (Data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? FFileInfo::DIRECTORY : FFileInfo::LType::FILE;
	rInfo.m_Size = rInfo.IsDirectory() ? 0 : fint((uint64(Data.nFileSizeHigh) << 32) | uint64(Data.nFileSizeLow));
	rInfo.m_ModifiedTime = (uint64(Data.ftLastWriteTime.dwHighDateTime) << 32) | uint64(Data.ftLastWriteTime.dwLowDateTime);

	const uint64 aChangeData[] = { uint64(rInfo.m_Type), rInfo.m_ModifiedTime, uint64(rInfo.m_Size) };
	rInfo.m_ChangeId = FHash64(aChangeData, sizeof(aChangeData));

	return true;
}

// ----------------------------------------------------------------
// Function:	GetFileTime
// Description:	N/A
// ----------------------------------------------------------------
uint64 FFileSystem::GetFileTime(const FString& File, LTime Time)
{
	const HANDLE hFile = CreateFile(File.GetPtr(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (hFile != INVALID_HANDLE_VALUE)
	{
		FILETIME CreatedTime;
		FILETIME ModifiedTime;

		const bool bSuccess = ::GetFileTime(hFile, &CreatedTime, nullptr, &ModifiedTime) != 0;
		const bool bClosed = CloseHandle(hFile) != 0;
		if (!bSuccess || !bClosed)
			return 0;

		if (Time == LTime::CREATED)
			return ((uint64)CreatedTime.dwHighDateTime << 32) | (uint64)CreatedTime.dwLowDateTime;
		else
			return ((uint64)ModifiedTime.dwHighDateTime << 32) | (uint64)ModifiedTime.dwLowDateTime;
	}

	return 0;
}

// ----------------------------------------------------------------
// Function:	GetLocalFileTime
// Description:	N/A
// ----------------------------------------------------------------
FString FFileSystem::GetLocalFileTime(const FString& File, LTime Time)
{
	const HANDLE hFile = CreateFile(File.GetPtr(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (hFile != INVALID_HANDLE_VALUE)
	{
		FILETIME CreatedTime;
		FILETIME ModifiedTime;
		SYSTEMTIME SystemTime;

		const bool bSuccess = ::GetFileTime(hFile, &CreatedTime, nullptr, &ModifiedTime) != 0;
		const bool bClosed = CloseHandle(hFile) != 0;
		if (!bSuccess || !bClosed)
			return "";

		if (Time == LTime::CREATED)
		{
			if (FileTimeToSystemTime(&CreatedTime, &SystemTime) == 0)
				return "";
		}
		else
		{
			if (FileTimeToSystemTime(&ModifiedTime, &SystemTime) == 0)
				return "";
		}

		return FStringFormat("%.4i-%.2i-%.2i", SystemTime.wYear, SystemTime.wMonth, SystemTime.wDay);
	}

	return "";
}

// ----------------------------------------------------------------
// Function:	EnumerateDrives
// Description:	N/A
// ----------------------------------------------------------------
FArray<FPath> FFileSystem::EnumerateDrives()
{
	FArray<FPath> Drives;

	DWORD Mask = GetLogicalDrives();
	for (char Drive = 'A'; Drive <= 'Z'; Drive++, Mask >>= 1)
	{
		if (Mask & 1)
			Drives.PushBack(FPath::ConstructDirectory(FStringFormat("%c:/", Drive)));
	}

	return Drives;
}

#endif
