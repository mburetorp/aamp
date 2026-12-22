// ----------------------------------------------------------------
// File: mod_song_pt.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/audio/mod/replayer/mod.h>

// ----------------------------------------------------------------
// Class:		FModuleSong_PT
// Description:	Protracker .mod
// ----------------------------------------------------------------
class FModuleSong_PT final : public FModuleSong
{
	friend class FModuleSongLoader;

public:
	// Trackers we attempt to identify during loading
	enum class LTracker
	{
		ULTIMATE_SOUNDTRACKER,				// Ultimate Soundtracker by Karsten Obarski for the Amiga from 1987, the first tracker
		SOUNDTRACKER,						// Ultimate Soundtracker variants (1988 - 1989) including Soundtracker II by The Exterminator and D.O.C SoundTracker
		NOISETRACKER,						// NoiseTracker by Mahoney and Kaktus (1989) [M.K]
		HIS_MASTERS_NOISETRACKER,			// NoiseTracker with synth sounds from the His Masters Noise musicdisk
		STARTREKKER,						// FLT and EXO identify StarTrekker by Exolon of Fairlight
		STARTREKKER_8,						// StarTrekker with 8 channels and a software mixer
		PROTRACKER,							// Protracker by Amiga Freelancers (1990)
		SOUNDTRACKER_26,					// Soundtracker 2.6 by MnemoTroN of Spreadpoint (1990) [MTN]
		ICETRACKER,							// IceTracker uses Soundtracker 2.6 format [IT10]
		CHIPTRACKER,						// ChipTracker by Kris of Anarchy [KRIS]
		OCTALYSER,							// Octalyser for the Atari STe and Falcon with up to 8 channels
		DIGITAL_TRACKER,					// Digital Tracker for the Atari Falcon [FA04-FA08]
		FASTTRACKER,						// FastTracker by Triton for the PC from 1993, FastTracker 2 writes the same signatures
		TAKETRACKER,						// TakeTracker for DOS [TDZ1-TDZ3] and [10CN-32CN]
		UNKNOWN,							// Unidentified tracker
		COUNT
	};

public:
	FModuleSong_PT() : FModuleSong(FModuleTracker::PROTRACKER) { }
	~FModuleSong_PT() = default;

	// Returns true if a FModuleChannel_PT::FLAG_* flag is set
	bool HasFlag(uint32 Flag) const { return (m_Flags & Flag) != 0; }
	// Returns true if specified tracker saved this module
	bool IsSavedBy(LTracker Tracker) const { return m_SavedBy == Tracker; }

private:
	LTracker m_SavedBy = LTracker::UNKNOWN;	// Tracker identified during loading
	uint32 m_Flags = 0;						// FModuleChannel_PT::FLAG_*
};
