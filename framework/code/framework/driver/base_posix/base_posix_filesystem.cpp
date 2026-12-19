// ----------------------------------------------------------------
// File: base_posix_filesystem.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#if defined F_PLATFORM_POSIX

#include <glob.h>
#include <fcntl.h>
#include <utime.h>
#include <errno.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <framework/base/platform/fileinfo.h>
#include <framework/base/platform/filesystem.h>
#include <framework/base/container/path.h>
#include <framework/base/hash/hash.h>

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

	struct stat Stat;
	struct dirent* pEntry;

	// Walk files
	{
		if (FullPathAndPattern.IsDirectoryPath())
			FullPathAndPattern.SetFilename("*");

		glob_t GlobResult{};
		glob(FullPathAndPattern.GetPtr(), GLOB_TILDE, 0, &GlobResult);

		for (size_t i = 0; i < GlobResult.gl_pathc; i++)
		{
			const char* pEntry = GlobResult.gl_pathv[i];

			if (stat(pEntry, &Stat) == 0 && !S_ISDIR(Stat.st_mode))
				rWalker.OnWalkFile(BasePath, PatternPath + FPath::ConstructFilename(pEntry).GetFilename());
		}

		globfree(&GlobResult);
	}

	// Walk directories
	{
		FullPathAndPattern.StripFilename();

		DIR* hDir = opendir(FullPathAndPattern.IsEmpty() ? "." : FullPathAndPattern.GetPtr());
		if (hDir == nullptr)
			return false;

		FString StatPath;

		while ((pEntry = readdir(hDir)) != nullptr)
		{
			if (pEntry->d_name[0] == '.')
				continue;

			StatPath = FullPathAndPattern;
			StatPath += pEntry->d_name;

			if (stat(StatPath.GetPtr(), &Stat) == 0 && S_ISDIR(Stat.st_mode))
			{
				const FPath DirectoryPath = PatternPath + FPath::ConstructDirectory(pEntry->d_name);

				rWalker.OnEnterDirectory(BasePath, DirectoryPath);

				if (bRecursive)
				{
					FPath NewPattern = DirectoryPath;
					NewPattern.SetFilename(PatternFilename);
					FFileSystem::Walk(BasePath, NewPattern, true, rWalker);
				}

				rWalker.OnLeaveDirectory(BasePath, DirectoryPath);
			}
		}

		closedir(hDir);
	}

	return true;
}

// ----------------------------------------------------------------
// Function:	CopyFile
// Description:	N/A
// ----------------------------------------------------------------
bool FFileSystem::CopyFile(const FString& SourceFile, const FString& DestinationFile)
{
	const int hSource = open(SourceFile.GetPtr(), O_RDONLY);
	if (hSource == -1)
		return false;

	const int hDestination = open(DestinationFile.GetPtr(), O_WRONLY | O_CREAT | O_TRUNC, 0666);
	if (hDestination == -1)
	{
		close(hSource);
		return false;
	}

	bool bSuccess = true;
	char aBuffer[8192];
	while (bSuccess)
	{
		ssize_t nRead;
		do
		{
			nRead = read(hSource, aBuffer, sizeof(aBuffer));
		}
		while (nRead < 0 && errno == EINTR);

		if (nRead == 0)
			break;
		if (nRead < 0)
		{
			bSuccess = false;
			break;
		}

		ssize_t nWritten = 0;
		while (nWritten < nRead)
		{
			ssize_t nResult;
			do
			{
				nResult = write(hDestination, aBuffer + nWritten, size_t(nRead - nWritten));
			}
			while (nResult < 0 && errno == EINTR);

			if (nResult <= 0)
			{
				bSuccess = false;
				break;
			}

			nWritten += nResult;
		}
	}

	if (close(hSource) != 0)
		bSuccess = false;
	if (close(hDestination) != 0)
		bSuccess = false;

	return bSuccess;
}

// ----------------------------------------------------------------
// Function:	RenameFile
// Description:	N/A
// ----------------------------------------------------------------
bool FFileSystem::RenameFile(const FString& OldFile, const FString& NewFile)
{
	return rename(OldFile.GetPtr(), NewFile.GetPtr()) == 0;
}

// ----------------------------------------------------------------
// Function:	CreateDirectory
// Description:	N/A
// ----------------------------------------------------------------
bool FFileSystem::CreateDirectory(const FString& Directory)
{
	return mkdir(Directory.GetPtr(), 0777) == 0;
}

// ----------------------------------------------------------------
// Function:	DeleteDirectory
// Description:	N/A
// ----------------------------------------------------------------
bool FFileSystem::DeleteDirectory(const FString& Directory)
{
	return rmdir(Directory.GetPtr()) == 0;
}

// ----------------------------------------------------------------
// Function:	SetCurrentDirectory
// Description:	N/A
// ----------------------------------------------------------------
bool FFileSystem::SetCurrentDirectory(const FString& Path)
{
	return chdir(Path.GetPtr()) == 0;
}

// ----------------------------------------------------------------
// Function:	GetCurrentDirectory
// Description:	N/A
// ----------------------------------------------------------------
FPath FFileSystem::GetCurrentDirectory()
{
	char* pWorkingDirectory = getcwd(nullptr, 0);
	if (pWorkingDirectory == nullptr)
		return FPath();

	const FPath WorkingDirectory = FPath::ConstructDirectory(pWorkingDirectory);
	free(pWorkingDirectory);
	return WorkingDirectory;
}

// ----------------------------------------------------------------
// Function:	TouchFile
// Description:	N/A
// ----------------------------------------------------------------
bool FFileSystem::TouchFile(const FString& File, bool bAllowCreate)
{
	const int ErrorCode = utime(File.GetPtr(), nullptr);
	if (ErrorCode == 0)
		return true;

	if (ErrorCode == -1 && errno == ENOENT && bAllowCreate)
	{
		FILE* pFile = fopen(File.GetPtr(), "w");
		if (pFile)
			return fclose(pFile) == 0;
	}

	return false;
}

// ----------------------------------------------------------------
// Function:	GetFileInfo
// Description:	N/A
// ----------------------------------------------------------------
bool FFileSystem::GetFileInfo(const FString& Filename, FFileInfo& rInfo)
{
	struct stat Stat;
	if (stat(Filename.GetPtr(), &Stat) != 0)
		return false;
	if (!S_ISREG(Stat.st_mode) && !S_ISDIR(Stat.st_mode))
		return false;

	rInfo.m_Type = S_ISDIR(Stat.st_mode) ? FFileInfo::DIRECTORY : FFileInfo::LType::FILE;
	rInfo.m_Size = rInfo.IsDirectory() ? 0 : fint(Stat.st_size);
#if defined F_PLATFORM_OSX
	rInfo.m_ModifiedTime = uint64(Stat.st_mtimespec.tv_sec) * 1000000000ull + uint64(Stat.st_mtimespec.tv_nsec);
#else
#if defined(__APPLE__)
	rInfo.m_ModifiedTime = uint64(Stat.st_mtimespec.tv_sec) * 1000000000ull + uint64(Stat.st_mtimespec.tv_nsec);
#else
	rInfo.m_ModifiedTime = uint64(Stat.st_mtim.tv_sec) * 1000000000ull + uint64(Stat.st_mtim.tv_nsec);
#endif
#endif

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
	struct stat s;
	if (stat(File.GetPtr(), &s) == 0)
		return Time == LTime::CREATED ? s.st_ctime : s.st_mtime;

	return 0;
}

// ----------------------------------------------------------------
// Function:	GetLocalFileTime
// Description:	N/A
// ----------------------------------------------------------------
FString FFileSystem::GetLocalFileTime(const FString& File, LTime Time)
{
	struct stat s;
	if (stat(File.GetPtr(), &s) == 0)
	{
		const time_t time = Time == LTime::CREATED ? s.st_ctime : s.st_mtime;

		char aBuffer[80];
		struct tm lt;
		localtime_r(&time, &lt);
		strftime(aBuffer, sizeof(aBuffer), "%F %X", &lt);

		return aBuffer;
	}

	return "";
}

// ----------------------------------------------------------------
// Function:	EnumerateDrives
// Description:	N/A
// ----------------------------------------------------------------
FArray<FPath> FFileSystem::EnumerateDrives()
{
	return FArray<FPath>{ FPath::ConstructDirectory("/") };
}

#endif
