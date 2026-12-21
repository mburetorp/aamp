// ----------------------------------------------------------------
// File: mod_util.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/base/container/string.h>

// ----------------------------------------------------------------
// Class:		FModuleUtil
// Description:	Shared tracker utilities
// ----------------------------------------------------------------
class FModuleUtil
{
public:
	// Number of notes in the MOD period table
	static constexpr int MOD_PERIOD_NOTES = 60;
	// Note and finetune to period table used by MOD and PSM16
	static const int16 MOD_PERIOD_TABLE[16][MOD_PERIOD_NOTES];
	// Protracker vibrato sine table
	static const int16 MOD_VIBRATO_SINE_TABLE[64];

	// Get the number of bytes ModPlug ADPCM data of n samples occupies
	static int GetAdpcmSize(int nSamples) { return 16 + (nSamples + 1) / 2; }
	// Decode ModPlug ADPCM data to 8-bit samples, samples past the end of the data are left as they are
	static void DecodeAdpcm(const uint8* pData, int nDataBytes, int8* pDest, int nSamples);
	// Get the Impulse Tracker name and version from the 12-bit version field of an IT or S3M header
	static FString GetImpulseTrackerName(uint16 Version);
	// Returns the Schism Tracker name and version from the module header
	static FString GetSchismTrackerName(uint16 Version, uint32 Reserved);
	// Get the OpenMPT name and version from a version with one byte per part
	static FString GetOpenMPTName(uint32 Version);
	// Get the output rate in Hz of GUS for a number of active voices
	static uint32 GetGusRate(int nVoices);
};

#define F_MOD_HANDLE_IO(p) do { if (!(p)) { FLog::Error("Read error at line %d", __LINE__); return false; } } while (0)
