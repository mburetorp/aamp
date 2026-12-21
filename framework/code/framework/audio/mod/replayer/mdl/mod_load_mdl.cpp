// ----------------------------------------------------------------
// File: mod_load_mdl.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/base/memory/memory.h>
#include <framework/base/container/array.h>
#include <framework/base/io/stream.h>
#include <framework/audio/mod/replayer/mod_load.h>
#include <framework/audio/mod/replayer/mod_util.h>
#include "mod_song_dt.h"
#include "mod_channel_dt.h"

// MDL constants
constexpr int MDL_FILE_HEADER_SIZE			= 5;
constexpr int MDL_BLOCK_HEADER_SIZE			= 6;
constexpr int MDL_INFO_SIZE					= 0x5B;
constexpr int MDL_SONG_NAME_LENGTH			= 32;
constexpr int MDL_SAMPLE_NAME_LENGTH		= 32;
constexpr int MDL_INSTRUMENT_HEADER_SIZE	= 34;
constexpr int MDL_PATTERN_HEADER_SIZE		= 18;
constexpr int MDL_OLD_PATTERN_SIZE			= 64;
constexpr int MDL_OLD_LAST_ROW				= 63;
constexpr int MDL_OLD_RANGE_END				= 119;
constexpr int MDL_SAMPLE_RECORD_SIZE		= 59;
constexpr int MDL_OLD_SAMPLE_RECORD_SIZE	= 57;
constexpr int MDL_ENVELOPE_RECORD_SIZE		= 33;
constexpr int MDL_MAX_PATTERNS				= 255;
constexpr int MDL_MAX_ORDERS				= 256;
constexpr int MDL_MAX_BLOCKS				= 11;

// Offsets in the info block
enum
{
	MDL_INFO_SONG_LENGTH					= 52,
	MDL_INFO_RESTART						= 54,
	MDL_INFO_MAIN_VOLUME					= 56,
	MDL_INFO_SPEED							= 57,
	MDL_INFO_BPM							= 58,
	MDL_INFO_PANS							= 59,
};

// Offsets in a sample record, where the old format has a 16-bit C4 frequency
enum
{
	MDL_SAMPLE_NUMBER						= 0,
	MDL_SAMPLE_NAME							= 1,
	MDL_SAMPLE_C4_FREQUENCY					= 41,
	MDL_OLD_SAMPLE_LENGTH					= 43,
	MDL_SAMPLE_LENGTH						= 45,
};

// Offsets after the length in a sample record
enum
{
	MDL_SAMPLE_LOOP_START					= 4,
	MDL_SAMPLE_LOOP_LENGTH					= 8,
	MDL_SAMPLE_VOLUME						= 12,
	MDL_SAMPLE_INFO							= 13,
};

// Entry Digitrakker resets every instrument entry to
constexpr uint8 MDL_DEFAULT_INSTRUMENT_ENTRY[FModuleSong_DT::INSTRUMENT_ENTRY_SIZE] = {
	0x00, 0x00, 0xFF, 0x40, 0x40, 0x00, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

// Envelopes Digitrakker fills every envelope number with before it loads the ones of the file
constexpr uint8 MDL_DEFAULT_ENVELOPES[FModuleSong_DT::NUM_ENVELOPES][FModuleSong_DT::ENVELOPE_SIZE] = {
	{ 0x01, 0x37, 0x04, 0x3F, 0x05, 0x29, 0x07, 0x0C, 0x05, 0x13, 0x09, 0x09, 0x38, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x12, 0x63 },
	{ 0x01, 0x20, 0x0B, 0x2A, 0x0F, 0x2F, 0x11, 0x2A, 0x17, 0x13, 0x10, 0x0F, 0x10, 0x13, 0x0D, 0x1F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x21, 0x70 },
	{ 0x01, 0x1F, 0x0B, 0x34, 0x16, 0x3F, 0x15, 0x3B, 0x10, 0x31, 0x0E, 0x23, 0x0C, 0x15, 0x0C, 0x06, 0x15, 0x00, 0x1A, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x12, 0x90 },
};

// IDs of the blocks, in the order of the block enum
constexpr char MDL_BLOCK_IDS[][3] = {
	"IN", "PA", "TR", "IS", "SA", "ME", "PN", "II", "VE", "PE", "FE"
};

// Blocks the loader reads, of which the last one of an ID counts
enum
{
	MDL_BLOCK_INFO,
	MDL_BLOCK_PATTERNS,
	MDL_BLOCK_TRACKS,
	MDL_BLOCK_SAMPLE_INFO,
	MDL_BLOCK_SAMPLES,
	MDL_BLOCK_MESSAGE,
	MDL_BLOCK_PATTERN_NAMES,
	MDL_BLOCK_INSTRUMENTS,
	MDL_BLOCK_VOLUME_ENVELOPES,
	MDL_BLOCK_PAN_ENVELOPES,
	MDL_BLOCK_FREQUENCY_ENVELOPES,
	MDL_NUM_BLOCKS
};

F_ASSERT_STATIC(MDL_NUM_BLOCKS == F_ARRAY_LENGTH(MDL_BLOCK_IDS));

// ----------------------------------------------------------------
// Struct:		MDL_Block
// Description:	Data of a block in the file
// ----------------------------------------------------------------
struct MDL_Block
{
	// Returns true if the block is in the file with at least a number of bytes
	bool HasSize(const uint32 Size) const { return m_pData != nullptr && m_Size >= Size; }

	const uint8* m_pData = nullptr;
	uint32 m_Size = 0;
};

// ----------------------------------------------------------------
// Struct:		MDL_PatternTracks
// Description:	Track numbers of the channels of a pattern
// ----------------------------------------------------------------
struct MDL_PatternTracks
{
	uint16 m_aTracks[FModuleSong_DT::MAX_CHANNELS] = {};
	int m_nRows = 0;
};

// ----------------------------------------------------------------
// Struct:		MDL_BitReader
// Description:	Reads the bits of a packed sample from the low bit of each byte up
// ----------------------------------------------------------------
struct MDL_BitReader
{
	// Returns the next bits, 0 past the end
	uint8 Read(const int nBits)
	{
		uint8 Value = 0;
		for (int i = 0; i < nBits; i++, m_BitPos++)
		{
			const uint32 Pos = m_BitPos >> 3;
			if (Pos < m_Size && (m_pData[Pos] >> (m_BitPos & 7)) & 1)
				Value |= uint8(1 << i);
		}

		return Value;
	}

	// Returns the decoded delta magnitude
	uint8 ReadDeltaSize()
	{
		if (Read(1) != 0)
			return Read(3);

		uint8 Value = 8;
		while (Read(1) == 0 && m_BitPos < m_Size * 8)
			Value = uint8(Value + 0x10);

		return uint8(Value + Read(4));
	}

	const uint8* m_pData = nullptr;
	uint32 m_Size = 0;
	uint32 m_BitPos = 0;
};

// ----------------------------------------------------------------
// Function:	MDL_Read16
// Description:	N/A
// ----------------------------------------------------------------
static uint16 MDL_Read16(const uint8* p)
{
	return uint16(p[0] | p[1] << 8);
}

// ----------------------------------------------------------------
// Function:	MDL_Read32
// Description:	N/A
// ----------------------------------------------------------------
static uint32 MDL_Read32(const uint8* p)
{
	return uint32(p[0]) | uint32(p[1]) << 8 | uint32(p[2]) << 16 | uint32(p[3]) << 24;
}

// ----------------------------------------------------------------
// Function:	MDL_ReadName
// Description:	N/A
// ----------------------------------------------------------------
static FString MDL_ReadName(const uint8* p, const int MaxLength)
{
	int Length = 0;
	while (Length < MaxLength && p[Length] != 0)
		Length++;

	FString Name(reinterpret_cast<const char*>(p), Length);
	Name.Trim();

	return Name;
}

// ----------------------------------------------------------------
// Function:	MDL_FindBlocks
// Description:	N/A
// ----------------------------------------------------------------
static void MDL_FindBlocks(const uint8* pFile, const uint32 FileSize, MDL_Block aBlocks[MDL_NUM_BLOCKS])
{
	uint32 Pos = MDL_FILE_HEADER_SIZE;
	int nBlocks = 0;

	while (Pos + MDL_BLOCK_HEADER_SIZE <= FileSize && nBlocks < MDL_MAX_BLOCKS)
	{
		const uint32 Length = MDL_Read32(pFile + Pos + 2);
		const uint32 DataPos = Pos + MDL_BLOCK_HEADER_SIZE;

		for (int i = 0; i < MDL_NUM_BLOCKS; i++)
		{
			if (pFile[Pos] == MDL_BLOCK_IDS[i][0] && pFile[Pos + 1] == MDL_BLOCK_IDS[i][1])
			{
				aBlocks[i].m_pData = pFile + DataPos;
				aBlocks[i].m_Size = FMin(Length, FileSize - DataPos);
				nBlocks++;
				break;
			}
		}

		if (Length > FileSize - DataPos)
			break;

		Pos = DataPos + Length;
	}
}

// ----------------------------------------------------------------
// Function:	MDL_UnpackTrack
// Description:	N/A
// ----------------------------------------------------------------
static void MDL_UnpackTrack(const uint8* pData, const uint32 Size, FArray<uint8>& rTrack)
{
	constexpr int CELL_SIZE = FModuleSong_DT::CELL_SIZE;

	rTrack.SetNum(FModuleSong_DT::MAX_ROWS * CELL_SIZE);
	rTrack.SetMemoryZero();

	uint32 Pos = 0;
	int Row = 0;
	while (Pos < Size && Row < FModuleSong_DT::MAX_ROWS)
	{
		const uint8 Byte = pData[Pos++];
		const int x = Byte >> 2;

		switch (Byte & 3)
		{
			case 0:
				Row += x + 1;
				break;
			case 1:
				for (int i = 0; i <= x && Row < FModuleSong_DT::MAX_ROWS; i++, Row++)
				{
					if (Row > 0)
						FMemory::Copy(&rTrack[Row * CELL_SIZE], &rTrack[(Row - 1) * CELL_SIZE], CELL_SIZE);
				}
				break;
			case 2:
				if (x < Row)
					FMemory::Copy(&rTrack[Row * CELL_SIZE], &rTrack[x * CELL_SIZE], CELL_SIZE);
				Row++;
				break;
			case 3:
				for (int i = 0; i < CELL_SIZE; i++)
				{
					if (Byte & (4 << i))
						rTrack[Row * CELL_SIZE + i] = Pos < Size ? pData[Pos++] : 0;
				}
				Row++;
				break;
		}
	}
}

// ----------------------------------------------------------------
// Function:	MDL_LoadTracks
// Description:	N/A
// ----------------------------------------------------------------
static void MDL_LoadTracks(const MDL_Block& Block, FArray<FArray<uint8>>& rTracks)
{
	// Track 0 represents an empty track
	rTracks.SetNum(1);
	MDL_UnpackTrack(nullptr, 0, rTracks[0]);

	if (!Block.HasSize(2))
		return;

	const int nTracks = MDL_Read16(Block.m_pData);
	uint32 Pos = 2;

	for (int i = 0; i < nTracks && Pos + 2 <= Block.m_Size; i++)
	{
		const uint32 Length = FMin(uint32(MDL_Read16(Block.m_pData + Pos)), Block.m_Size - Pos - 2);
		rTracks.SetNum(rTracks.GetNum() + 1);
		MDL_UnpackTrack(Block.m_pData + Pos + 2, Length, rTracks[rTracks.GetNum() - 1]);
		Pos += 2 + Length;
	}
}

// ----------------------------------------------------------------
// Function:	MDL_LoadPatternTracks
// Description:	N/A
// ----------------------------------------------------------------
static void MDL_LoadPatternTracks(const MDL_Block& Block, const bool bOld, FArray<MDL_PatternTracks>& rPatterns)
{
	if (!Block.HasSize(1))
		return;

	const int nPatterns = FMin(int(Block.m_pData[0]), MDL_MAX_PATTERNS);
	uint32 Pos = 1;

	for (int i = 0; i < nPatterns; i++)
	{
		MDL_PatternTracks Pattern;
		const uint8* pPattern = Block.m_pData + Pos;

		if (bOld)
		{
			if (Pos + MDL_OLD_PATTERN_SIZE > Block.m_Size)
				break;

			// Old patterns always have 32 tracks
			for (int iChannel = 0; iChannel < FModuleSong_DT::MAX_CHANNELS; iChannel++)
				Pattern.m_aTracks[iChannel] = MDL_Read16(pPattern + iChannel * 2);

			Pattern.m_nRows = MDL_OLD_LAST_ROW + 1;
			Pos += MDL_OLD_PATTERN_SIZE;
		}
		else
		{
			if (Pos + MDL_PATTERN_HEADER_SIZE > Block.m_Size)
				break;

			const int nChannels = pPattern[0];
			if (Pos + MDL_PATTERN_HEADER_SIZE + nChannels * 2 > Block.m_Size)
				break;

			for (int iChannel = 0; iChannel < FMin(nChannels, FModuleSong_DT::MAX_CHANNELS); iChannel++)
				Pattern.m_aTracks[iChannel] = MDL_Read16(pPattern + MDL_PATTERN_HEADER_SIZE + iChannel * 2);

			Pattern.m_nRows = pPattern[1] + 1;
			Pos += MDL_PATTERN_HEADER_SIZE + nChannels * 2;
		}

		rPatterns.PushBack(Pattern);
	}

	if (rPatterns.GetNum() < nPatterns)
		FLog::Warning("MDL: Patterns block is truncated");
}

// ----------------------------------------------------------------
// Function:	MDL_CountChannels
// Description:	Count channels through the last enabled channel
// ----------------------------------------------------------------
static int MDL_CountChannels(const uint8 aPans[FModuleSong_DT::MAX_CHANNELS])
{
	int nChannels = 1;
	for (int i = 0; i < FModuleSong_DT::MAX_CHANNELS; i++)
	{
		if (!(aPans[i] & FModuleSong_DT::PAN_OFF))
			nChannels = i + 1;
	}

	return nChannels;
}

// ----------------------------------------------------------------
// Function:	MDL_TurnOffUnusedChannels
// Description:	Disable trailing channels with no pattern data
// ----------------------------------------------------------------
static void MDL_TurnOffUnusedChannels(const FArray<MDL_PatternTracks>& Patterns, const FArray<FArray<uint8>>& Tracks, uint8 aPans[FModuleSong_DT::MAX_CHANNELS])
{
	const int nChannels = MDL_CountChannels(aPans);
	int iLastUsed = 0;

	for (const MDL_PatternTracks& Pattern : Patterns)
	{
		for (int iChannel = iLastUsed + 1; iChannel < nChannels; iChannel++)
		{
			const int iTrack = Pattern.m_aTracks[iChannel];
			if (iTrack == 0 || iTrack >= Tracks.GetNum())
				continue;

			const FArray<uint8>& Track = Tracks[iTrack];
			for (int i = 0; i < Pattern.m_nRows * FModuleSong_DT::CELL_SIZE; i++)
			{
				if (Track[i] != 0)
				{
					iLastUsed = iChannel;
					break;
				}
			}
		}
	}

	for (int i = iLastUsed + 1; i < FModuleSong_DT::MAX_CHANNELS; i++)
		aPans[i] |= FModuleSong_DT::PAN_OFF;
}

// ----------------------------------------------------------------
// Function:	MDL_HasSampleStatus
// Description:	Returns true if a cell has E8x in either column
// ----------------------------------------------------------------
static bool MDL_HasSampleStatus(const uint8* pCell)
{
	const bool bColumn1 = (pCell[3] & 0xF) == FModuleChannel_DT::EFFECT_EXTENDED && pCell[4] >> 4 == FModuleChannel_DT::EXTENDED_SAMPLE_STATUS;
	const bool bColumn2 = pCell[3] >> 4 == FModuleChannel_DT::EFFECT_EXTENDED && pCell[5] >> 4 == FModuleChannel_DT::EXTENDED_SAMPLE_STATUS;

	return bColumn1 || bColumn2;
}

// ----------------------------------------------------------------
// Function:	MDL_MakeNote
// Description:	Choose the first nonempty effect column for display
// ----------------------------------------------------------------
static FModuleNote MDL_MakeNote(const uint8* pCell, const int Index)
{
	FModuleNote Note;
	Note.m_Index = uint16(Index);

	if (pCell[0] == FModuleChannel_DT::NOTE_OFF)
		Note.m_NoteNumber = F_MOD_NOTE_KEY_OFF;
	else if (pCell[0] > 0 && pCell[0] <= F_MOD_MAX_NOTES)
		Note.m_NoteNumber = sint8(pCell[0] - 1);

	Note.m_iInstrument = int16(pCell[1] - 1);
	Note.m_VolumeColumn = pCell[2];

	const uint8 Effect1 = pCell[3] & 0xF;
	const uint8 Effect2 = pCell[3] >> 4;
	if (Effect1 != 0)
	{
		Note.m_Effect = Effect1;
		Note.m_EffectParam = pCell[4];
	}
	else if (Effect2 != 0)
	{
		Note.m_Effect = uint8(Effect2 <= FModuleChannel_DT::EFFECT_TREMOR + 1 ? Effect2 + 15 : Effect2);
		Note.m_EffectParam = pCell[5];
	}

	return Note;
}

// ----------------------------------------------------------------
// Function:	MDL_LoadPattern
// Description:	Build pattern cells and display notes from tracks
// ----------------------------------------------------------------
static void MDL_LoadPattern(const MDL_PatternTracks& Pattern, const FArray<FArray<uint8>>& Tracks, const int nChannels, FModulePattern& rPattern, FArray<uint8>& rCells, bool& rbSampleStatus)
{
	constexpr int CELL_SIZE = FModuleSong_DT::CELL_SIZE;

	rCells.SetNum(Pattern.m_nRows * nChannels * CELL_SIZE);
	rCells.SetMemoryZero();

	for (int iChannel = 0; iChannel < nChannels; iChannel++)
	{
		const int iTrack = Pattern.m_aTracks[iChannel];
		if (iTrack == 0 || iTrack >= Tracks.GetNum())
			continue;

		const FArray<uint8>& Track = Tracks[iTrack];
		for (int Row = 0; Row < Pattern.m_nRows; Row++)
		{
			const uint8* pCell = &Track[Row * CELL_SIZE];
			FMemory::Copy(&rCells[(Row * nChannels + iChannel) * CELL_SIZE], pCell, CELL_SIZE);
			rbSampleStatus |= MDL_HasSampleStatus(pCell);
		}
	}

	FArray<FModuleNote> Notes;
	for (int i = 0; i < Pattern.m_nRows * nChannels; i++)
	{
		const FModuleNote Note = MDL_MakeNote(&rCells[i * CELL_SIZE], i);
		if (!Note.IsEmpty())
			Notes.PushBack(Note);
	}

	rPattern.Construct(Notes, Pattern.m_nRows);
}

// ----------------------------------------------------------------
// Function:	MDL_LoadOrders
// Description:	N/A
// ----------------------------------------------------------------
static void MDL_LoadOrders(const uint8* pOrders, const int nOrders, const int nPatterns, uint16* pSongOrders)
{
	int nBadOrders = 0;
	for (int i = 0; i < nOrders; i++)
	{
		pSongOrders[i] = pOrders[i];
		if (pSongOrders[i] >= nPatterns)
		{
			// Substitute pattern 0 for missing patterns
			pSongOrders[i] = 0;
			nBadOrders++;
		}
	}

	if (nBadOrders > 0)
		FLog::Warning("MDL: %i orders play a pattern past the %i patterns", nBadOrders, nPatterns);
}

// ----------------------------------------------------------------
// Function:	MDL_LoadInstruments
// Description:	Returns the highest instrument number
// ----------------------------------------------------------------
static int MDL_LoadInstruments(const MDL_Block& Block, uint8* pInstrumentMemory, const uint32 MemorySize)
{
	// Instruments of the file are copied over the reset ones
	for (int i = 0; i < FModuleSong_DT::MAX_INSTRUMENTS; i++)
	{
		uint8* pInstrument = pInstrumentMemory + i * FModuleSong_DT::INSTRUMENT_SIZE;
		FMemory::Fill(pInstrument, FModuleSong_DT::INSTRUMENT_ENTRIES, ' ');

		for (int iEntry = 0; iEntry < (FModuleSong_DT::INSTRUMENT_SIZE - FModuleSong_DT::INSTRUMENT_ENTRIES) / FModuleSong_DT::INSTRUMENT_ENTRY_SIZE; iEntry++)
			FMemory::Copy(pInstrument + FModuleSong_DT::INSTRUMENT_ENTRIES + iEntry * FModuleSong_DT::INSTRUMENT_ENTRY_SIZE, MDL_DEFAULT_INSTRUMENT_ENTRY, FModuleSong_DT::INSTRUMENT_ENTRY_SIZE);
	}

	if (!Block.HasSize(1))
		return 0;

	int nInstruments = 0;
	uint32 Pos = 1;

	for (int i = 0; i < Block.m_pData[0] && Pos + 2 <= Block.m_Size; i++)
	{
		const uint8 Number = Block.m_pData[Pos];
		const uint32 Size = FMin(uint32(MDL_INSTRUMENT_HEADER_SIZE - 2 + Block.m_pData[Pos + 1] * FModuleSong_DT::INSTRUMENT_ENTRY_SIZE), Block.m_Size - Pos - 2);
		const uint32 Address = uint32((Number - 1) & 0xFF) * FModuleSong_DT::INSTRUMENT_SIZE;

		// Instrument entries can overlap the next instrument
		FMemory::Copy(pInstrumentMemory + Address, Block.m_pData + Pos + 2, FMin(Size, MemorySize - Address));
		nInstruments = FMax(nInstruments, int(Number));
		Pos += 2 + Size;
	}

	return nInstruments;
}

// ----------------------------------------------------------------
// Function:	MDL_LoadEnvelopes
// Description:	N/A
// ----------------------------------------------------------------
static void MDL_LoadEnvelopes(const MDL_Block& Block, const uint8 aDefault[FModuleSong_DT::ENVELOPE_SIZE], uint8 aEnvelopes[][FModuleSong_DT::ENVELOPE_SIZE])
{
	// Use default envelopes for missing entries
	for (int i = 0; i < FModuleSong_DT::MAX_ENVELOPES; i++)
		FMemory::Copy(aEnvelopes[i], aDefault, FModuleSong_DT::ENVELOPE_SIZE);

	if (!Block.HasSize(1))
		return;

	for (int i = 0; i < Block.m_pData[0]; i++)
	{
		const uint32 Pos = 1 + i * MDL_ENVELOPE_RECORD_SIZE;
		if (Pos + MDL_ENVELOPE_RECORD_SIZE > Block.m_Size)
			break;

		const uint8 iEnvelope = Block.m_pData[Pos];
		if (iEnvelope < FModuleSong_DT::MAX_ENVELOPES)
			FMemory::Copy(aEnvelopes[iEnvelope], Block.m_pData + Pos + 1, FModuleSong_DT::ENVELOPE_SIZE);
	}
}

// ----------------------------------------------------------------
// Function:	MDL_LoadSampleHeaders
// Description:	Returns the highest instrument number created from old-format samples
// ----------------------------------------------------------------
static int MDL_LoadSampleHeaders(const MDL_Block& Block, const bool bOld, FModuleSong_DT::LSampleHeader* pHeaders, uint8* pInstrumentMemory)
{
	if (!Block.HasSize(1))
		return 0;

	const uint32 RecordSize = bOld ? MDL_OLD_SAMPLE_RECORD_SIZE : MDL_SAMPLE_RECORD_SIZE;
	int nInstruments = 0;

	for (int i = 0; i < Block.m_pData[0]; i++)
	{
		const uint8* pRecord = Block.m_pData + 1 + i * RecordSize;
		if (1 + (i + 1) * RecordSize > Block.m_Size)
			break;
		if (pRecord[MDL_SAMPLE_NUMBER] == 0)
			continue;

		const int iSample = pRecord[MDL_SAMPLE_NUMBER] - 1;
		const uint8* pValues = pRecord + (bOld ? MDL_OLD_SAMPLE_LENGTH : MDL_SAMPLE_LENGTH);

		FModuleSong_DT::LSampleHeader& rHeader = pHeaders[iSample];
		rHeader.m_C4Frequency = bOld ? MDL_Read16(pRecord + MDL_SAMPLE_C4_FREQUENCY) : MDL_Read32(pRecord + MDL_SAMPLE_C4_FREQUENCY);
		rHeader.m_Length = MDL_Read32(pValues);
		rHeader.m_Length += rHeader.m_Length & 1;
		rHeader.m_LoopStart = MDL_Read32(pValues + MDL_SAMPLE_LOOP_START);
		rHeader.m_LoopLength = MDL_Read32(pValues + MDL_SAMPLE_LOOP_LENGTH);
		rHeader.m_Info = pValues[MDL_SAMPLE_INFO];

		// Instrument plays the volume of the sample unless it is 0
		if (bOld && rHeader.m_Length > 0)
		{
			uint8* pInstrument = pInstrumentMemory + iSample * FModuleSong_DT::INSTRUMENT_SIZE;
			uint8* pEntry = pInstrument + FModuleSong_DT::INSTRUMENT_ENTRIES;
			const uint8 Volume = pValues[MDL_SAMPLE_VOLUME];

			FMemory::Copy(pInstrument, pRecord + MDL_SAMPLE_NAME, MDL_SAMPLE_NAME_LENGTH);
			pEntry[0] = pRecord[MDL_SAMPLE_NUMBER];
			pEntry[1] = MDL_OLD_RANGE_END;
			pEntry[2] = Volume != 0 ? Volume : 0xFF;
			pEntry[3] = Volume != 0 ? FModuleChannel_DT::ENTRY_USED : 0;
			nInstruments = FMax(nInstruments, iSample + 1);
		}
	}

	return nInstruments;
}

// ----------------------------------------------------------------
// Function:	MDL_UnpackSample
// Description:	N/A
// ----------------------------------------------------------------
static void MDL_UnpackSample(const uint8* pData, const uint32 Size, const bool b16Bit, FArray<uint8>& rBytes)
{
	MDL_BitReader Reader;
	Reader.m_pData = pData;
	Reader.m_Size = Size;

	uint8 Delta = 0;
	for (int i = 0; i < rBytes.GetNum(); i++)
	{
		// Low bytes of 16-bit samples are stored uncompressed
		if (b16Bit && (i & 1) == 0)
		{
			rBytes[i] = Reader.Read(8);
			continue;
		}

		const uint8 Sign = Reader.Read(1) != 0 ? 0xFF : 0;
		const uint8 Value = Reader.ReadDeltaSize();
		Delta = uint8(Delta + (Value ^ Sign));
		rBytes[i] = Delta;
	}
}

// ----------------------------------------------------------------
// Function:	MDL_ReadSampleData
// Description:	Returns the file position after the sample
// ----------------------------------------------------------------
static uint32 MDL_ReadSampleData(const MDL_Block& Block, const uint32 Pos, const FModuleSong_DT::LSampleHeader& Header, FArray<uint8>& rBytes, bool& rbTruncated)
{
	rBytes.SetNum(int(Header.m_Length));
	rBytes.SetMemoryZero();

	const uint32 Packing = (Header.m_Info >> 2) & 3;
	if (Packing == 0)
	{
		const uint32 nRead = Pos < Block.m_Size ? FMin(Header.m_Length, Block.m_Size - Pos) : 0;
		if (nRead < Header.m_Length)
			rbTruncated = true;
		if (nRead > 0)
			FMemory::Copy(rBytes.GetPtr(), Block.m_pData + Pos, nRead);

		return Pos + Header.m_Length;
	}

	const uint32 PackedSize = Pos + 4 <= Block.m_Size ? MDL_Read32(Block.m_pData + Pos) : 0;
	const uint32 nRead = Pos + 4 < Block.m_Size ? FMin(PackedSize, Block.m_Size - Pos - 4) : 0;
	if (Pos + 4 > Block.m_Size || nRead < PackedSize)
		rbTruncated = true;
	if (nRead > 0)
		MDL_UnpackSample(Block.m_pData + Pos + 4, nRead, Packing == 2, rBytes);

	return Pos + 4 + PackedSize;
}

// ----------------------------------------------------------------
// Function:	MDL_SetSampleData
// Description:	N/A
// ----------------------------------------------------------------
static void MDL_SetSampleData(FModuleSample& rSample, const FArray<uint8>& Bytes, const bool b16Bit)
{
	if (b16Bit)
	{
		FArray<int16> PCM;
		PCM.SetNum(rSample.m_nSamples);

		for (int i = 0; i < rSample.m_nSamples; i++)
			PCM[i] = int16(Bytes[i * 2] | Bytes[i * 2 + 1] << 8);

		rSample.m_Waveform.Allocate(PCM.GetPtr(), uint(rSample.m_nSamples));
	}
	else
	{
		rSample.m_Waveform.Allocate(reinterpret_cast<const int8*>(Bytes.GetPtr()), uint(rSample.m_nSamples));
	}
}

// ----------------------------------------------------------------
// Function:	MDL_SetSampleLoop
// Description:	N/A
// ----------------------------------------------------------------
static void MDL_SetSampleLoop(FModuleSample& rSample, const FModuleSong_DT::LSampleHeader& Header, const FModuleSong_DT::LSampleVariant Variant, int& rnBadLoops)
{
	const bool bVariant = Variant != FModuleSong_DT::SAMPLE_VARIANT_NONE;
	const bool bLoop = bVariant ? Variant != FModuleSong_DT::SAMPLE_VARIANT_NO_LOOP : Header.m_LoopLength != 0;
	const bool bBidirectional = bVariant ? Variant == FModuleSong_DT::SAMPLE_VARIANT_BIDIRECTIONAL : Header.IsBidirectional();

	rSample.m_LoopMode = FModuleWaveform::LLoopMode::NONE;
	if (!bLoop)
		return;

	// Limit the loop to the last sample byte
	const uint32 LastByte = Header.m_Length - 1;
	const uint32 End = Header.m_LoopLength != 0 ? FMin(LastByte, Header.m_LoopStart + Header.m_LoopLength) : LastByte;

	const uint32 SampleSize = Header.GetSampleSize();
	const int LoopStart = int(Header.m_LoopStart / SampleSize);
	const int LoopEnd = int(End / SampleSize);

	if (LoopEnd <= LoopStart)
	{
		if (Variant == FModuleSong_DT::SAMPLE_VARIANT_NONE)
			rnBadLoops++;

		return;
	}

	rSample.m_LoopMode = bBidirectional ? FModuleWaveform::LLoopMode::BIDIRECTIONAL : FModuleWaveform::LLoopMode::FORWARD;
	rSample.m_LoopStart = LoopStart;
	rSample.m_LoopEnd = LoopEnd;
}

// ----------------------------------------------------------------
// Function:	MDL_LoadSamples
// Description:	N/A
// ----------------------------------------------------------------
static void MDL_LoadSamples(const MDL_Block& Block, const FModuleSong_DT::LSampleHeader* pHeaders, const bool bSampleVariants, FArray<FUniquePtr<FModuleSample>>& rSamples)
{
	const int nVariants = bSampleVariants ? FModuleSong_DT::NUM_SAMPLE_VARIANTS : 1;

	rSamples.SetNum(FModuleSong_DT::MAX_SAMPLES * nVariants);
	for (FUniquePtr<FModuleSample>& rSample : rSamples)
		rSample.Reset(new FModuleSample);

	if (Block.m_pData == nullptr)
		return;

	FArray<uint8> Bytes;
	uint32 Pos = 0;
	bool bTruncated = false;
	int nBadLoops = 0;

	for (int i = 0; i < FModuleSong_DT::MAX_SAMPLES; i++)
	{
		const FModuleSong_DT::LSampleHeader& Header = pHeaders[i];
		if (Header.m_Length == 0)
			continue;

		Pos = MDL_ReadSampleData(Block, Pos, Header, Bytes, bTruncated);

		// E8x needs a sample copy for each loop variant
		for (int Variant = 0; Variant < nVariants; Variant++)
		{
			FModuleSample& rSample = *rSamples[i + Variant * FModuleSong_DT::MAX_SAMPLES];
			rSample.m_bValid = true;
			rSample.m_Volume = 64;
			rSample.m_Panning = 128;
			rSample.m_nSamples = int(Header.m_Length / Header.GetSampleSize());
			MDL_SetSampleLoop(rSample, Header, FModuleSong_DT::LSampleVariant(Variant), nBadLoops);
			MDL_SetSampleData(rSample, Bytes, Header.Is16Bit());
		}
	}

	if (bTruncated)
		FLog::Warning("MDL: Sample data is truncated");
	if (nBadLoops > 0)
		FLog::Warning("MDL: %i loops end at or before their start and play without the loop", nBadLoops);
}

// ----------------------------------------------------------------
// Function:	LoadMDL
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSongLoader::LoadMDL(FUniquePtr<FModuleSong>& rResult, FReader& rStream, const FModulePreferences&, FModuleInfo* pModuleInfo)
{
	FArray<uint8> File;
	File.SetNum(int(rStream.GetSize() - rStream.GetPosition()));
	F_MOD_HANDLE_IO(rStream.Read(File.GetPtr(), File.GetNum()) == File.GetNum());

	const uint8* pFile = File.GetPtr();
	const uint32 FileSize = uint32(File.GetNum());
	if (FileSize < MDL_FILE_HEADER_SIZE || FMemory::Compare(pFile, "DMDL", 4) != 0)
	{
		FLog::Error("MDL: Not an MDL module");
		return false;
	}

	// Versions 1.0 and 1.1 load the same way and 0.0 has no instruments and 64 rows a pattern
	const uint8 Version = pFile[4];
	const bool bOld = Version < 0x10;

	if (Version >> 4 > 1)
	{
		FLog::Error("MDL: Format version %X.%X is not supported", Version >> 4, Version & 0xF);
		return false;
	}

	MDL_Block aBlocks[MDL_NUM_BLOCKS];
	MDL_FindBlocks(pFile, FileSize, aBlocks);

	const uint8* pInfo = aBlocks[MDL_BLOCK_INFO].m_pData;
	const uint32 InfoSize = aBlocks[MDL_BLOCK_INFO].m_Size;
	if (pInfo == nullptr || InfoSize < MDL_INFO_SIZE)
	{
		FLog::Error("MDL: No info block");
		return false;
	}

	const int nOrders = MDL_Read16(pInfo + MDL_INFO_SONG_LENGTH);
	if (nOrders == 0 || nOrders > MDL_MAX_ORDERS || MDL_INFO_SIZE + uint32(nOrders) > InfoSize)
	{
		FLog::Error("MDL: Song length of %i orders is not supported", nOrders);
		return false;
	}

	// Patterns are ignored without the tracks
	FArray<FArray<uint8>> Tracks;
	FArray<MDL_PatternTracks> PatternTracks;
	MDL_LoadTracks(aBlocks[MDL_BLOCK_TRACKS], Tracks);
	if (aBlocks[MDL_BLOCK_TRACKS].m_pData != nullptr)
		MDL_LoadPatternTracks(aBlocks[MDL_BLOCK_PATTERNS], bOld, PatternTracks);

	if (PatternTracks.IsEmpty())
	{
		FLog::Error("MDL: No patterns");
		return false;
	}

	FModuleSong_DT& rSong = Create<FModuleSong_DT>(rResult);

	FMemory::Copy(rSong.m_aPans, pInfo + MDL_INFO_PANS, FModuleSong_DT::MAX_CHANNELS);
	MDL_TurnOffUnusedChannels(PatternTracks, Tracks, rSong.m_aPans);
	const int nChannels = MDL_CountChannels(rSong.m_aPans);

	// Patterns keep their cells for the replayer and the notes to show
	bool bSampleVariants = false;
	rSong.AllocatePatterns(PatternTracks.GetNum());
	rSong.m_PatternCells.SetNum(PatternTracks.GetNum());
	for (int i = 0; i < PatternTracks.GetNum(); i++)
		MDL_LoadPattern(PatternTracks[i], Tracks, nChannels, rSong.m_Patterns[i], rSong.m_PatternCells[i], bSampleVariants);

	MDL_LoadOrders(pInfo + MDL_INFO_SIZE, nOrders, rSong.m_Patterns.GetNum(), rSong.m_aOrders);

	for (int Kind = 0; Kind < FModuleSong_DT::NUM_ENVELOPES; Kind++)
		MDL_LoadEnvelopes(aBlocks[MDL_BLOCK_VOLUME_ENVELOPES + Kind], MDL_DEFAULT_ENVELOPES[Kind], rSong.m_aEnvelopes[Kind]);

	// Old format makes instruments of the samples after the instruments are reset
	const int nFileInstruments = MDL_LoadInstruments(bOld ? MDL_Block() : aBlocks[MDL_BLOCK_INSTRUMENTS], rSong.m_InstrumentMemory, uint32(sizeof(rSong.m_InstrumentMemory)));

	// Sample headers are ignored without the sample data
	const MDL_Block SampleInfo = aBlocks[MDL_BLOCK_SAMPLES].m_pData != nullptr ? aBlocks[MDL_BLOCK_SAMPLE_INFO] : MDL_Block();
	const int nSampleInstruments = MDL_LoadSampleHeaders(SampleInfo, bOld, rSong.m_aSampleHeaders, rSong.m_InstrumentMemory);
	const int nInstruments = FMax(nFileInstruments, nSampleInstruments);

	MDL_LoadSamples(aBlocks[MDL_BLOCK_SAMPLES], rSong.m_aSampleHeaders, bSampleVariants, rSong.m_Samples);

	// Channel selects the sample for any instrument
	rSong.AllocateInstruments<FModuleInstrument>(FModuleSong_DT::MAX_INSTRUMENTS);
	for (FUniquePtr<FModuleInstrument>& rInstrument : rSong.m_Instruments)
	{
		rInstrument->m_bValid = true;
		rInstrument->AssignSongSamples(rSong.m_Samples);
	}

	// Restart order past the order list plays order 0
	const int iRestart = MDL_Read16(pInfo + MDL_INFO_RESTART);
	if (iRestart >= nOrders)
		FLog::Warning("MDL: Restart order %i is past the %i orders", iRestart, nOrders);

	for (int i = 0; i < nChannels; i++)
		rSong.m_aInitialPanning[i] = uint8(((rSong.m_aPans[i] & 0x7F) >> 3) * 17);

	rSong.m_MainVolume = pInfo[MDL_INFO_MAIN_VOLUME];
	rSong.m_bSampleVariants = bSampleVariants;
	// Digitrakker has one GUS voice for each channel
	rSong.m_GusRate = FModuleUtil::GetGusRate(nChannels);
	rSong.m_bLoaded = true;
	rSong.m_nOrders = uint16(nOrders);
	rSong.m_nChannels = uint8(nChannels);
	rSong.m_InitialTempo = pInfo[MDL_INFO_BPM];
	rSong.m_InitialSpeed = pInfo[MDL_INFO_SPEED];
	rSong.m_InitialGlobalVolume = 64;
	rSong.m_iRestartPosition = uint16(iRestart < nOrders ? iRestart : 0);

	if (pModuleInfo)
	{
		for (int i = 0; i < nInstruments; i++)
			pModuleInfo->m_InstrumentNames.PushBack(MDL_ReadName(rSong.m_InstrumentMemory + i * FModuleSong_DT::INSTRUMENT_SIZE, FModuleSong_DT::INSTRUMENT_ENTRIES));

		pModuleInfo->m_Name = MDL_ReadName(pInfo, MDL_SONG_NAME_LENGTH);
		pModuleInfo->m_Format = bOld ? "MDL 0.0 (Digitrakker)" : "MDL (Digitrakker)";
		pModuleInfo->m_TrackerName = "Digitrakker";
	}

	return true;
}
