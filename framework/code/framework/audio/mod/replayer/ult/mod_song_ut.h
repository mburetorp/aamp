// ----------------------------------------------------------------
// File: mod_song_ut.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/audio/mod/replayer/mod.h>

// ----------------------------------------------------------------
// Class:		FModuleSong_UT
// Description:	Ultra Tracker .ult
// ----------------------------------------------------------------
class FModuleSong_UT final : public FModuleSong
{
	friend class FModuleSongLoader;

public:
	static constexpr int MAX_CHANNELS	= 32;
	static constexpr int MAX_SAMPLES	= 255;
	static constexpr int ROWS			= 64;
	static constexpr int NOTES			= 96;
	static constexpr int CELL_SIZE		= 5;

	// Offsets in a cell, where the high nibble of the effects byte is effect 1 and the low nibble effect 2
	enum
	{
		CELL_NOTE,
		CELL_SAMPLE,
		CELL_EFFECTS,
		CELL_PARAM2,
		CELL_PARAM1,
	};

	// Sample loop and direction variants for effect 5
	enum LSampleVariant
	{
		SAMPLE_VARIANT_NONE,
		SAMPLE_VARIANT_NO_LOOP,
		SAMPLE_VARIANT_FLIPPED,
		SAMPLE_VARIANT_REVERSE,
		SAMPLE_VARIANT_REVERSE_LOOP,
		SAMPLE_VARIANT_REVERSE_FLIPPED,
		NUM_SAMPLE_VARIANTS
	};

	// Sample header with the GUS addresses of the sample, in words for 16-bit samples
	struct LSampleHeader
	{
		// GUS voice control bits from the bidi byte
		enum
		{
			BIDI_16BIT			= F_BIT(2),
			BIDI_LOOP			= F_BIT(3),
			BIDI_BIDIRECTIONAL	= F_BIT(4),
		};

		// Returns true if the sample has 16-bit data
		bool Is16Bit() const { return (m_Bidi & BIDI_16BIT) != 0; }
		// Returns the number of samples in GUS memory
		uint32 GetLength() const { return m_End - m_Start; }

		uint32 m_LoopStart = 0;							// In bytes
		uint32 m_LoopEnd = 0;
		uint32 m_Start = 0;								// GUS address
		uint32 m_End = 0;
		int16 m_FineTune = 0;							// Added to the frequency
		uint8 m_Volume = 0;								// 0 - 255
		uint8 m_Bidi = 0;
		uint16 m_aPeriods[NOTES] = {};					// Periods of the notes, 57272720 / period Hz
	};

public:
	FModuleSong_UT() : FModuleSong(FModuleTracker::ULTRA_TRACKER) { }
	~FModuleSong_UT() = default;

	// Returns the header of a sample number, where number 0 and the numbers past the samples have no data
	const LSampleHeader& GetSampleHeader(int iSample) const { return m_aSampleHeaders[iSample]; }
	// Returns the cell of a channel on a row of a pattern, where the rows past the pattern are empty
	const uint8* GetCell(int iPattern, int Row, int iChannel) const;
	// Returns the pan of a channel from the header (0 - 15)
	uint8 GetPan(int iChannel) const { return m_aPans[iChannel]; }
	// Returns true if the samples have the variants of effect 5
	bool HasSampleVariants() const { return m_bSampleVariants; }
	// Returns the rate GUS mixes at with a voice for each channel
	uint32 GetGusRate() const { return m_GusRate; }

private:
	static constexpr uint8 EMPTY_CELL[CELL_SIZE] = {};

	FArray<FArray<uint8>> m_PatternCells;				// Cells of each pattern, rows of the channels
	LSampleHeader m_aSampleHeaders[MAX_SAMPLES + 1];	// Sample headers by sample number
	uint32 m_GusRate = 44100;							// Output rate of the GUS
	uint8 m_aPans[MAX_CHANNELS] = {};					// Pans of the header (0 - 15)
	bool m_bSampleVariants = false;						// Sample variants for effect 5
};

// ----------------------------------------------------------------
// Function:	GetCell
// Description:	N/A
// ----------------------------------------------------------------
inline const uint8* FModuleSong_UT::GetCell(const int iPattern, const int Row, const int iChannel) const
{
	if (Row >= ROWS)
		return EMPTY_CELL;

	return &m_PatternCells[iPattern][(Row * GetNumChannels() + iChannel) * CELL_SIZE];
}
