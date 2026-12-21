// ----------------------------------------------------------------
// File: mod_song_psm.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/audio/mod/replayer/mod.h>
#include <framework/audio/mod/replayer/mod_util.h>

// ----------------------------------------------------------------
// Class:		FModuleSong_PSM
// Description:	Epic MegaGames MASI .psm newer format with song scripts
// ----------------------------------------------------------------
class FModuleSong_PSM final : public FModuleSong
{
	friend class FModuleSongLoader;

public:
	static constexpr int MAX_SAMPLES		= 256;
	static constexpr int MAX_CHANNELS		= 32;
	static constexpr uint32 C4_FREQUENCY	= 8448;

	// Script ops
	enum LOp : uint8
	{
		OP_END								= 0x00,		// Ends the sub song
		OP_PLAY								= 0x01,		// Pattern ID
		OP_PLAY_RANGE						= 0x02,		// Pattern ID, first row, end row
		OP_JUMP_COUNT						= 0x03,		// MLPR jumps to the line regardless of count
		OP_JUMP								= 0x04,		// Line
		OP_CHANNEL_FLAGS					= 0x05,		// Channel, bit 0 of the channel flags
		OP_SPEED							= 0x07,		// Speed
		OP_TEMPO							= 0x08,		// BPM
		OP_SAMPLE_MAP						= 0x0C,		// First instrument, end instrument, sample, sample add
		OP_CHANNEL_PANNING					= 0x0D,		// Channel, panning, surround and centre flags
		OP_CHANNEL_VOLUME					= 0x0E,		// Channel, volume
	};

	// Script line
	struct LLine
	{
		uint8 m_Op = OP_END;
		uint8 m_aArgs[6] = { };
		uint16 m_iOrder = 0;							// Order of a play op
	};

	// Sub song of the module, played from the first line
	struct LSubSong
	{
		FArray<LLine> m_Lines;
		uint8 m_nChannels = 0;
	};

	// Sub song and line of an order
	struct LOrderLine
	{
		uint16 m_iSubSong = 0;
		uint16 m_iLine = 0;
	};

	// Sampler header used by replayer
	struct LSampleHeader
	{
		uint32 m_C4Frequency = C4_FREQUENCY;
		uint8 m_Volume = 0;								// 0 - 127, 255 to start silent
		uint8 m_Type2 = 0;								// Bit 0 for surround and bit 1 for centre
		bool m_bPlayable = false;						// Has data
	};

public:
	FModuleSong_PSM() : FModuleSong(FModuleTracker::MASI) { }
	~FModuleSong_PSM() = default;

	// Returns a sub song
	const LSubSong& GetSubSong(int i) const { return m_SubSongs[i]; }
	// Returns the sub song and script line of an order
	const LOrderLine& GetOrderLine(int i) const { return m_OrderLines[i]; }
	// Returns the sample header of a sample number
	const LSampleHeader& GetSampleHeader(int i) const { return m_aSampleHeaders[i]; }

	// Returns the vibrato or tremolo waveform value at the given position
	static uint8 GetWaveform(int Waveform, uint8 Position, uint8 SignPosition);
	// Update the supplied vibrato or tremolo nibbles
	static void MergeNibbles(uint8& rValue, uint8 Param);

private:
	FArray<LSubSong> m_SubSongs;						// Sub songs in file order
	FArray<LOrderLine> m_OrderLines;					// Sub song and line of each order
	LSampleHeader m_aSampleHeaders[MAX_SAMPLES];		// Sample headers by sample number
};

// ----------------------------------------------------------------
// Function:	GetWaveform
// Description:	N/A
// ----------------------------------------------------------------
inline uint8 FModuleSong_PSM::GetWaveform(int Waveform, uint8 Position, uint8 SignPosition)
{
	const int Index = (Position >> 2) & 0x1F;

	switch (Waveform)
	{
		case 0:
			// MLPR and LPR use half of the Protracker sine wave for the vibrato and tremolo
			return uint8(FModuleUtil::MOD_VIBRATO_SINE_TABLE[Index]);
		case 1:
			return sint8(SignPosition) < 0 ? uint8(0xFF - Index * 8) : uint8(Index * 8);
		default:
			return 0xFF;
	}
}

// ----------------------------------------------------------------
// Function:	MergeNibbles
// Description:	N/A
// ----------------------------------------------------------------
inline void FModuleSong_PSM::MergeNibbles(uint8& rValue, uint8 Param)
{
	if (Param & 0x0F)
		rValue = uint8((rValue & 0xF0) | (Param & 0x0F));
	if (Param & 0xF0)
		rValue = uint8((rValue & 0x0F) | (Param & 0xF0));
}
