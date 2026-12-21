// ----------------------------------------------------------------
// File: mod_song_dt.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/audio/mod/replayer/mod.h>

// ----------------------------------------------------------------
// Class:		FModuleSong_DT
// Description:	Digitrakker .mdl
// ----------------------------------------------------------------
class FModuleSong_DT final : public FModuleSong
{
	friend class FModuleSongLoader;

public:
	static constexpr int MAX_CHANNELS			= 32;
	static constexpr int MAX_INSTRUMENTS		= 255;
	static constexpr int MAX_SAMPLES			= 255;
	static constexpr int MAX_ENVELOPES			= 64;
	static constexpr int MAX_ROWS				= 256;
	static constexpr int CELL_SIZE				= 6;		// Note, instrument, volume, effects byte and the params of both columns
	static constexpr int INSTRUMENT_SIZE		= 0x100;	// Name and entries of an instrument
	static constexpr int INSTRUMENT_ENTRIES		= 0x20;
	static constexpr int INSTRUMENT_ENTRY_SIZE	= 14;
	static constexpr int ENVELOPE_SIZE			= 32;
	static constexpr uint8 PAN_OFF				= 0x80;		// Pan with this bit turns the channel off

	// Envelopes of an instrument entry
	enum LEnvelope
	{
		ENVELOPE_VOLUME,
		ENVELOPE_PAN,
		ENVELOPE_FREQUENCY,
		NUM_ENVELOPES
	};

	// Sample loop variants selected by E8x
	enum LSampleVariant
	{
		SAMPLE_VARIANT_NONE,
		SAMPLE_VARIANT_NO_LOOP,
		SAMPLE_VARIANT_FORWARD,
		SAMPLE_VARIANT_BIDIRECTIONAL,
		NUM_SAMPLE_VARIANTS
	};

	// Sample header with lengths and loops in bytes, also for 16-bit samples
	struct LSampleHeader
	{
		// Bits in the info byte
		enum
		{
			INFO_16BIT							= F_BIT(0),
			INFO_BIDIRECTIONAL					= F_BIT(1),
		};

		// Returns true if the sample has 16-bit data
		bool Is16Bit() const { return (m_Info & INFO_16BIT) != 0; }
		// Returns true if the loop plays back and forth
		bool IsBidirectional() const { return (m_Info & INFO_BIDIRECTIONAL) != 0; }
		// Returns the bytes per sample
		uint32 GetSampleSize() const { return Is16Bit() ? 2 : 1; }

		uint32 m_C4Frequency = 8363;
		uint32 m_Length = 0;					// Rounded up to even
		uint32 m_LoopStart = 0;
		uint32 m_LoopLength = 0;				// 0 for no loop
		uint8 m_Info = 0;
	};

public:
	FModuleSong_DT() : FModuleSong(FModuleTracker::DIGITRAKKER) { }
	~FModuleSong_DT() = default;

	// Returns a byte of the instrument memory, where instrument n starts at (n - 1) * 100h
	uint8 GetInstrumentByte(uint16 Address) const { return m_InstrumentMemory[Address]; }
	// Returns an envelope, 15 points of x and y followed by the sustain and loop bytes
	const uint8* GetEnvelope(LEnvelope Envelope, int iEnvelope) const { return m_aEnvelopes[Envelope][iEnvelope & (MAX_ENVELOPES - 1)]; }
	// Returns the header of a sample index, sample number - 1
	const LSampleHeader& GetSampleHeader(int iSample) const { return m_aSampleHeaders[iSample]; }
	// Returns the cell of a channel on a row of a pattern
	const uint8* GetCell(int iPattern, int Row, int iChannel) const { return &m_PatternCells[iPattern][(Row * GetNumChannels() + iChannel) * CELL_SIZE]; }
	// Returns the last row of a pattern
	int GetLastRow(int iPattern) const { return GetPattern(iPattern).GetNumRows() - 1; }
	// Returns the pan of a channel from the header (0 - 127), with PAN_OFF for a channel that is off
	uint8 GetPan(int iChannel) const { return m_aPans[iChannel]; }
	// Returns the main volume of the header (0 - 255)
	uint8 GetMainVolume() const { return m_MainVolume; }
	// Returns true if the samples have loop variants for E8x
	bool HasSampleVariants() const { return m_bSampleVariants; }
	// Returns the rate GUS mixes at with a voice for each channel
	uint32 GetGusRate() const { return m_GusRate; }

private:
	FArray<FArray<uint8>> m_PatternCells;									// Cells of each pattern, rows of the channels
	LSampleHeader m_aSampleHeaders[MAX_SAMPLES];							// Sample headers by sample index
	uint32 m_GusRate = 44100;												// Output rate of the GUS
	uint8 m_InstrumentMemory[0x10000] = {};									// 255 instruments and a slot past them
	uint8 m_aEnvelopes[NUM_ENVELOPES][MAX_ENVELOPES][ENVELOPE_SIZE] = {};	// Envelopes by kind and number
	uint8 m_aPans[MAX_CHANNELS] = {};										// Pans of the header
	uint8 m_MainVolume = 255;												// Main volume of the header (0 - 255)
	bool m_bSampleVariants = false;											// Sample loop variants for E8x
};
