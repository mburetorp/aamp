// ----------------------------------------------------------------
// File: mod_song_mt.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/audio/mod/replayer/mod.h>

// ----------------------------------------------------------------
// Class:		FModuleSong_MT
// Description:	MultiTracker .mtm
// ----------------------------------------------------------------
class FModuleSong_MT final : public FModuleSong
{
	friend class FModuleSongLoader;

public:
	static constexpr int MAX_SAMPLES	= 63;
	static constexpr int NUM_ROWS		= 64;

	// Sample header for replayer, as MultiTracker loads it
	struct LSampleHeader
	{
		// Returns true for loops of 8 bytes or more
		bool IsLooped() const { return m_LoopEnd - m_LoopStart >= 8; }

		uint32 m_Length = 0;
		uint32 m_LoopStart = 0;
		uint32 m_LoopEnd = 0;
		sint8 m_FineTune = 0;			// Signed byte in MultiTracker
		uint8 m_Volume = 0;				// 0 - 64
	};

public:
	FModuleSong_MT() : FModuleSong(FModuleTracker::MULTI_TRACKER) { }
	~FModuleSong_MT() = default;

	// Returns the sample header of a sample number - 1
	const LSampleHeader& GetSampleHeader(int i) const { return m_aSampleHeaders[i]; }

private:
	LSampleHeader m_aSampleHeaders[MAX_SAMPLES];	// Sample headers by sample number - 1
};
