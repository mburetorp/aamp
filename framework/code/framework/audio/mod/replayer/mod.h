// ----------------------------------------------------------------
// File: mod.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/base/class.h>
#include <framework/base/container/string.h>
#include "mod_instrument.h"
#include "mod_constants.h"
#include "mod_pattern.h"

class FReader;

// Supported tracker emulations
enum class FModuleTracker
{
	PROTRACKER,							// Protracker / The Ultimate Soundtracker and variants
	FASTTRACKER_2,						// Fasttracker II
	SCREAM_TRACKER_2,					// Scream Tracker 2
	SCREAM_TRACKER_3,					// Scream Tracker 3
	IMPULSE_TRACKER,					// Impulse Tracker
	MULTI_TRACKER,						// MultiTracker
	MASI,								// Epic MegaGames MASI
	MASI_OLD,							// Epic MegaGames MASI (older format)
	COMPOSER_669,						// Composer 669
	POLY_TRACKER,						// PolyTracker
	DIGITRAKKER,						// Digitrakker
	ULTRA_TRACKER,						// Ultra Tracker
	X_TRACKER							// X-Tracker
};

// ----------------------------------------------------------------
// Struct:		FModuleInfo
// Description:	Optional module information
// ----------------------------------------------------------------
struct FModuleInfo
{
	FString m_Name;
	FString m_Comment;
	FString m_TrackerName;
	FString m_Format;
	FArray<FString> m_InstrumentNames;
	bool m_bVolumeColumn = true;		// If the file format uses volume column
};

// ----------------------------------------------------------------
// Struct:		FModulePreferences
// Description:	N/A
// ----------------------------------------------------------------
struct FModulePreferences
{
	int m_StereoSeparation = 50;		// MOD only: 0 - 100
	bool m_bNTSC = false;				// MOD only: Use NTSC clock rate as opposed to PAL
	bool m_bConvertS3MToIT = false;		// S3M only: Play a module saved by Impulse Tracker with the IT replayer
};

// ----------------------------------------------------------------
// Class:		FModuleSong
// Description:	Base class for a tracker song
// ----------------------------------------------------------------
class FModuleSong : public FClass
{
	F_CLASS_DECLARE(FModuleSong, FClass);

	friend class FModuleSongLoader;

public:
	virtual ~FModuleSong() = default;

	// Returns true if loaded
	bool IsLoaded() const { return m_bLoaded; }
	// Returns true if this song is emulating the specified tracker
	bool IsTracker(FModuleTracker Tracker) const { return m_Tracker == Tracker; }
	// Returns the tracker emulation of this song
	FModuleTracker GetTracker() const { return m_Tracker; }
	// Returns the initial tempo (BPM)
	int GetInitialTempo() const { return m_InitialTempo; }
	// Returns the initial speed
	int GetInitialSpeed() const { return m_InitialSpeed; }
	// Returns the initial global volume
	int GetInitialGlobalVolume() const { return m_InitialGlobalVolume; }
	// Returns the initial panning for a channel
	int GetInitialPanning(int i) const { return m_aInitialPanning[i]; }
	// Returns the OPL2 channel (0 - 8) that a channel plays on or -1 for a sample channel
	int GetAdlibChannel(int i) const { return m_aAdlibChannel[i]; }
	// Returns the OPL2 parameters of an instrument or nullptr for a sample instrument
	const FModuleAdlibInstrument* GetAdlibInstrument(int i) const { return m_Instruments[i]->m_bAdlib ? &m_Instruments[i]->m_Adlib : nullptr; }
	// Returns the output gain (0 - 128)
	int GetMixVolume() const { return m_MixVolume; }
	// Returns the linear output gain of sample channels
	float32 GetMixGain() const { return float32(m_MixVolume) / 128.0f; }
	// Returns the linear output gain of AdLib channels
	float32 GetAdlibGain() const { return m_AdlibGain; }
	// Returns the panning separation
	int GetPanningSeparation() const { return m_PanningSeparation; }
	// Returns the restart position if playback is looping
	int GetRestartPosition() const { return m_iRestartPosition; }
	// Returns the number of channels
	int GetNumChannels() const { return m_nChannels; }
	// Returns the number of patterns
	int GetNumPatterns() const { return m_Patterns.GetNum(); }
	// Returns the number of orders
	int GetNumOrders() const { return m_nOrders; }
	// Returns the number of instruments
	int GetNumInstruments() const { return m_Instruments.GetNum(); }
	// Returns the number of samples
	int GetNumSamples() const { return m_Samples.GetNum(); }
	// Returns a pattern order by index
	int GetOrder(int i) const { return m_aOrders[i]; }
	// Returns a pattern by index
	const FModulePattern& GetPattern(int i) const { return m_Patterns[i]; }
	// Returns a instrument by index
	const FModuleInstrument& GetInstrument(int i) const { return *m_Instruments[i]; }
	// Returns a sample by index
	const FModuleSample& GetSample(int i) const { return *m_Samples[i]; }

	// Returns true if the specified note is valid for the specified instrument
	bool IsValidNote(int iInstrument, int Note) const;
	// Returns true if the specified index is a valid pattern
	bool IsValidPattern(int iPattern) const { return m_Patterns.IsValidIndex(iPattern); }
	// Returns true if the pattern is in the file and not an empty one
	bool IsPatternStored(int iPattern) const { return iPattern >= 0 && iPattern < m_nStoredPatterns; }
	// Returns true if the specified index is a valid instrument
	bool IsValidInstrument(int iInstrument) const;
	// Returns true if the specified instrument and sample index is valid
	bool IsValidInstrumentSample(int iInstrument, int iSample) const;

	// Load any supported module or return nullptr
	static FUniquePtr<FModuleSong> Load(FReader&, const FModulePreferences&, FModuleInfo * = nullptr);

protected:
	explicit FModuleSong(FModuleTracker Tracker);

private:
	// Prepare song after properly loaded
	void Prepare();

	// Allocate n patterns
	void AllocatePatterns(int n) { AllocatePatterns(n, n); }
	// Allocate n patterns, the ones from nStored are empty for missing patterns
	void AllocatePatterns(int n, int nStored);
	// Allocate n instruments, T is the instrument class of the tracker
	template <typename T> void AllocateInstruments(int n);

private:
	FArray<FModulePattern> m_Patterns;						// Pattern list
	FArray<FUniquePtr<FModuleInstrument>> m_Instruments;	// Instrument list
	FArray<FUniquePtr<FModuleSample>> m_Samples;			// Sample list that the instruments point into

	FModuleTracker m_Tracker;								// Tracker emulation
	float32 m_AdlibGain = 1.0f;								// Gain of the OPL2 channels against the sample channels
	uint16 m_nOrders = 0;									// Number of pattern orders (song length)
	uint16 m_nStoredPatterns = 0;							// Number of patterns in file, rest are empty
	uint16 m_iRestartPosition = 0;							// Restart position when looping
	uint16 m_InitialTempo = 0;								// Initial tempo (BPM)
	uint8 m_InitialSpeed = 0;								// Initial speed
	uint8 m_InitialGlobalVolume = 0;						// 0 - 64 (0 - 128 in IT)
	uint8 m_PanningSeparation = 128;						// 0 - 128
	uint8 m_MixVolume = 128;								// Output gain, 0 - 128
	uint8 m_aInitialPanning[F_MOD_MAX_CHANNELS] = {};		// Panning for all channels, 0 - 255 (0 - 64, 100 for surround and bit 7 set when muted in IT)
	sint8 m_aAdlibChannel[F_MOD_MAX_CHANNELS];				// OPL2 channel for all channels, -1 for a sample channel
	uint16 m_aOrders[F_MOD_MAX_ORDERS] = {};				// Pattern orders
	uint8 m_nChannels = 0;									// Number of channels
	bool m_bLoaded = false;									// If loaded
};

// ----------------------------------------------------------------
// Function:	AllocateInstruments
// Description:	N/A
// ----------------------------------------------------------------
template <typename T>
void FModuleSong::AllocateInstruments(int n)
{
	m_Instruments.SetNum(n);

	for (FUniquePtr<FModuleInstrument>& rInstrument : m_Instruments)
		rInstrument.Reset(new T);
}
