// ----------------------------------------------------------------
// File: mod_load.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include "mod.h"

class FModuleSong_IT;

// ----------------------------------------------------------------
// Class:		FModuleSongLoader
// Description:	N/A
// ----------------------------------------------------------------
class FModuleSongLoader
{
public:
	// Load .mod module
	static bool LoadMOD(FUniquePtr<FModuleSong>& rResult, FReader& rStream, const FModulePreferences& Preferences, FModuleInfo* pModuleInfo);
	// Load .mtm module
	static bool LoadMTM(FUniquePtr<FModuleSong>& rResult, FReader& rStream, const FModulePreferences& Preferences, FModuleInfo* pModuleInfo);
	// Load .s3m module
	static bool LoadS3M(FUniquePtr<FModuleSong>& rResult, FReader& rStream, const FModulePreferences& Preferences, FModuleInfo* pModuleInfo);
	// Load .xm module
	static bool LoadXM(FUniquePtr<FModuleSong>& rResult, FReader& rStream, const FModulePreferences& Preferences, FModuleInfo* pModuleInfo);
	// Load .it module
	static bool LoadIT(FUniquePtr<FModuleSong>& rResult, FReader& rStream, const FModulePreferences& Preferences, FModuleInfo* pModuleInfo);
	// Load .psm module
	static bool LoadPSM(FUniquePtr<FModuleSong>& rResult, FReader& rStream, const FModulePreferences& Preferences, FModuleInfo* pModuleInfo);
	// Load .stm module
	static bool LoadSTM(FUniquePtr<FModuleSong>& rResult, FReader& rStream, const FModulePreferences& Preferences, FModuleInfo* pModuleInfo);
	// Load .669 module
	static bool Load669(FUniquePtr<FModuleSong>& rResult, FReader& rStream, const FModulePreferences& Preferences, FModuleInfo* pModuleInfo);
	// Load .ptm module
	static bool LoadPTM(FUniquePtr<FModuleSong>& rResult, FReader& rStream, const FModulePreferences& Preferences, FModuleInfo* pModuleInfo);
	// Load .mdl module
	static bool LoadMDL(FUniquePtr<FModuleSong>& rResult, FReader& rStream, const FModulePreferences& Preferences, FModuleInfo* pModuleInfo);
	// Load .ult module
	static bool LoadULT(FUniquePtr<FModuleSong>& rResult, FReader& rStream, const FModulePreferences& Preferences, FModuleInfo* pModuleInfo);
	// Load .dmf module
	static bool LoadDMF(FUniquePtr<FModuleSong>& rResult, FReader& rStream, const FModulePreferences& Preferences, FModuleInfo* pModuleInfo);

private:
	// Create a song of type T
	template <typename T> static T& Create(FUniquePtr<FModuleSong>& rResult);
	// Returns an instrument for the loader to fill in, T is the instrument class of the tracker
	template <typename T> static T& GetInstrument(FModuleSong& rSong, int i);
	// Convert a loaded .s3m module to how Impulse Tracker loads it
	static void ConvertS3MToIT(FModuleSong_IT& rSong, const struct S3M_ConvertITParams& Params);
	// Load the PSM16 module of a loaded .psm file
	static bool LoadPSM16(FUniquePtr<FModuleSong>& rResult, const FArray<uint8>& File, FModuleInfo* pModuleInfo);
};

// ----------------------------------------------------------------
// Function:	Create
// Description:	N/A
// ----------------------------------------------------------------
template <typename T>
T& FModuleSongLoader::Create(FUniquePtr<FModuleSong>& rResult)
{
	T* pSong = new T;
	rResult.Reset(pSong);

	return *pSong;
}

// ----------------------------------------------------------------
// Function:	GetInstrument
// Description:	N/A
// ----------------------------------------------------------------
template <typename T>
T& FModuleSongLoader::GetInstrument(FModuleSong& rSong, const int i)
{
	return static_cast<T&>(*rSong.m_Instruments[i]);
}
